#include "Icons.h"
#include "MainWindow.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QImage>
#include <QKeySequence>
#include <QLatin1String>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTabBar>
#include <QTest>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QToolButton>
#include <QWidget>

#include <cmath>
#include <cstdio>

namespace {

QColor hexColor(const char *hex)
{
    return QColor(QLatin1String(hex));
}

double wcagContrast(const QColor &a, const QColor &b)
{
    auto linear = [](int channel) {
        const double srgb = static_cast<double>(channel) / 255.0;
        return srgb <= 0.04045 ? srgb / 12.92 : std::pow((srgb + 0.055) / 1.055, 2.4);
    };
    auto luma = [&](const QColor &color) {
        return 0.2126 * linear(color.red()) + 0.7152 * linear(color.green())
            + 0.0722 * linear(color.blue());
    };
    const double l1 = luma(a);
    const double l2 = luma(b);
    const double lighter = l1 > l2 ? l1 : l2;
    const double darker = l1 > l2 ? l2 : l1;
    return (lighter + 0.05) / (darker + 0.05);
}

void assertButtonIconStroke(QToolButton *button,
                            const QString &objectName,
                            const QString &path,
                            const QColor &color,
                            QIcon::Mode mode)
{
    QVERIFY2(button != nullptr, qPrintable(objectName));
    const QPixmap want = Icons::stroke(path, 16, color);
    const qreal dpr = want.devicePixelRatio();
    const QPixmap got = button->icon().pixmap(QSize(16, 16), dpr, mode);
    QCOMPARE(got.devicePixelRatio(), dpr);
    QVERIFY2(got.toImage() == want.toImage(),
             qPrintable(QStringLiteral("%1 %2 %3 stroke=%4 pixmap mismatch at dpr=%5")
                            .arg(objectName, path,
                                 mode == QIcon::Disabled ? QStringLiteral("QIcon::Disabled")
                                                         : QStringLiteral("QIcon::Normal"),
                                 color.name())
                            .arg(dpr)));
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
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(drag != nullptr);
    QVERIFY(editor != nullptr);
    QVERIFY(page != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(surface != nullptr);
    QVERIFY(menuButton != nullptr);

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
    QVERIFY2(colorNear(leftOfSurface, frame, 8),
             qPrintable(QStringLiteral("frame left of editorSurface %1 want %2")
                            .arg(leftOfSurface.name(), frame.name())));
    QVERIFY2(colorNear(aboveSurface, frame, 8),
             qPrintable(QStringLiteral("frame above editorSurface %1 want %2")
                            .arg(aboveSurface.name(), frame.name())));

    {
        const QImage image = window.grab().toImage();
        QVERIFY2(!image.isNull(), "FAIL grab for titleRow divider scan");
        const qreal dpr = image.devicePixelRatio();
        const QColor mid = palette.color(QPalette::Mid);
        const QColor midlight = palette.color(QPalette::Midlight);
        const int y = titleRow->mapTo(&window, QPoint(0, titleRow->height() - 1)).y();
        int hits = 0;
        const int x1 = qMax(9, window.width() - 8);
        for (int x = 8; x < x1; ++x) {
            const int px = qBound(0, qRound(static_cast<qreal>(x) * dpr), image.width() - 1);
            const int py = qBound(0, qRound(static_cast<qreal>(y) * dpr), image.height() - 1);
            const QColor pixel = image.pixelColor(px, py);
            if (colorNear(pixel, mid, 8) || colorNear(pixel, midlight, 8)) {
                ++hits;
            }
        }
        QVERIFY2(hits < 4,
                 qPrintable(QStringLiteral("full-width Mid/Midlight line under titleRow hits=%1")
                                .arg(hits)));
    }

    if (!sidebar->isVisible()) {
        QCOMPARE(surface->mapTo(&window, QPoint(0, 0)).x(), 8);
    }

    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(tabBar != nullptr);
    QVERIFY(tabBar->count() > 0);
    const QRect tab = tabBar->tabRect(tabBar->currentIndex());
    const QColor light = palette.color(QPalette::Light);
    const QColor pillPx =
        sampleWindowPixel(window, tabBar, QPoint(tab.center().x(), 8));
    qInfo().noquote() << (dark ? "dark" : "light") << "pill" << pillPx.name();
    QVERIFY2(colorNear(pillPx, light, 6),
             qPrintable(QStringLiteral("pill fill %1 want %2").arg(pillPx.name(), light.name())));

    const bool restoreHidden = !sidebar->isVisible();
    if (restoreHidden) {
        auto *openButton = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
        QVERIFY(openButton != nullptr);
        QTest::mouseClick(openButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QVERIFY(sidebar->isVisible());
    }
    {
        const QImage image = window.grab().toImage();
        QVERIFY2(!image.isNull(), "FAIL grab for expanded titleRow divider scan");
        const qreal dpr = image.devicePixelRatio();
        const QColor mid = palette.color(QPalette::Mid);
        const QColor midlight = palette.color(QPalette::Midlight);
        const int y = titleRow->mapTo(&window, QPoint(0, titleRow->height())).y();
        int hits = 0;
        const int x0 = 8;
        const int x1 = surface->mapTo(&window, QPoint(0, 0)).x();
        QVERIFY2(x1 > x0, "FAIL expanded divider scan x range is empty");
        for (int x = x0; x < x1; ++x) {
            const int px = qBound(0, qRound(static_cast<qreal>(x) * dpr), image.width() - 1);
            const int py = qBound(0, qRound(static_cast<qreal>(y) * dpr), image.height() - 1);
            const QColor pixel = image.pixelColor(px, py);
            if (colorNear(pixel, mid, 8) || colorNear(pixel, midlight, 8)) {
                ++hits;
            }
        }
        QVERIFY2(hits < 4,
                 qPrintable(QStringLiteral("expanded Mid/Midlight line under titleRow hits=%1")
                                .arg(hits)));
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
    QVERIFY2(!colorNear(leftEdge, hairline, 8),
             qPrintable(QStringLiteral("sidebar left edge is hairline %1").arg(leftEdge.name())));
    QVERIFY2(!colorNear(rightEdge, hairline, 8),
             qPrintable(QStringLiteral("sidebar right edge is hairline %1").arg(rightEdge.name())));
    QVERIFY2(colorNear(leftEdge, frame, 8),
             qPrintable(QStringLiteral("sidebar left edge %1 want frame %2")
                            .arg(leftEdge.name(), frame.name())));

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
    QCOMPARE(sidebar->mapTo(&window, QPoint(0, 0)).x(), 8);
    QCOMPARE(surface->mapTo(&window, QPoint(0, 0)).x(), 236);
#ifndef Q_OS_MACOS
    QCOMPARE(menuButton->mapTo(&window, QPoint(0, 0)).x(), 8);
    QCOMPARE(menuButton->mapTo(&window, QPoint(0, 0)).x(), sidebar->mapTo(&window, QPoint(0, 0)).x());
#endif
    const QColor leftOfSidebar =
        sampleWindowPixel(window, sidebar, QPoint(-2, qMax(12, sidebar->height() / 2)));
    QVERIFY2(colorNear(leftOfSidebar, frame, 8),
             qPrintable(QStringLiteral("frame left of sidebar %1 want %2")
                            .arg(leftOfSidebar.name(), frame.name())));
    if (restoreHidden) {
        auto *closeButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
        QVERIFY(closeButton != nullptr);
        QTest::mouseClick(closeButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QVERIFY(!sidebar->isVisible());
    }
}

} // namespace

class ThemeTest : public QObject
{
    Q_OBJECT

private:
    void assertExactPalette(const QPalette &palette, Qt::ColorScheme scheme) const
    {
        const bool dark = scheme == Qt::ColorScheme::Dark;
        const QColor window = hexColor(dark ? "#22272E" : "#D8DCE2");
        const QColor base = hexColor(dark ? "#171B20" : "#F3F5F7");
        const QColor alternate = hexColor(dark ? "#1C2127" : "#E4E7EB");
        const QColor text = hexColor(dark ? "#E6E8EB" : "#1A1F26");
        const QColor highlight = hexColor(dark ? "#6B8FC4" : "#3E5C8A");
        const QColor highlightedText = hexColor(dark ? "#171B20" : "#F3F5F7");
        const QColor mid = hexColor(dark ? "#3E4650" : "#B0B6BE");
        const QColor midlight = hexColor(dark ? "#323940" : "#C4C9D0");
        const QColor darkRole = hexColor(dark ? "#0F1215" : "#7A828C");
        const QColor lightRole = hexColor(dark ? "#2C333B" : "#EEF0F3");
        const QColor toolTipBase = hexColor(dark ? "#E6E8EB" : "#1A1F26");
        const QColor toolTipText = hexColor(dark ? "#171B20" : "#F3F5F7");
        const QColor disabledText = hexColor(dark ? "#8A929C" : "#7A828C");

        const QPalette::ColorGroup groups[] = {
            QPalette::Active,
            QPalette::Inactive,
        };
        for (QPalette::ColorGroup group : groups) {
            QCOMPARE(palette.color(group, QPalette::Window), window);
            QCOMPARE(palette.color(group, QPalette::Button), window);
            QCOMPARE(palette.color(group, QPalette::Base), base);
            QCOMPARE(palette.color(group, QPalette::AlternateBase), alternate);
            QCOMPARE(palette.color(group, QPalette::Text), text);
            QCOMPARE(palette.color(group, QPalette::WindowText), text);
            QCOMPARE(palette.color(group, QPalette::ButtonText), text);
            QCOMPARE(palette.color(group, QPalette::Highlight), highlight);
            QCOMPARE(palette.color(group, QPalette::HighlightedText), highlightedText);
            QCOMPARE(palette.color(group, QPalette::Mid), mid);
            QCOMPARE(palette.color(group, QPalette::Midlight), midlight);
            QCOMPARE(palette.color(group, QPalette::Dark), darkRole);
            QCOMPARE(palette.color(group, QPalette::Light), lightRole);
            QCOMPARE(palette.color(group, QPalette::ToolTipBase), toolTipBase);
            QCOMPARE(palette.color(group, QPalette::ToolTipText), toolTipText);
            QCOMPARE(palette.color(group, QPalette::PlaceholderText), disabledText);
            QCOMPARE(palette.color(group, QPalette::Shadow), darkRole);
            QCOMPARE(palette.color(group, QPalette::Accent), highlight);
            QCOMPARE(palette.color(group, QPalette::Link), highlight);
            QCOMPARE(palette.color(group, QPalette::LinkVisited), highlight);
            QCOMPARE(palette.color(group, QPalette::BrightText), highlightedText);
        }

        QCOMPARE(palette.color(QPalette::Disabled, QPalette::Text), disabledText);
        QCOMPARE(palette.color(QPalette::Disabled, QPalette::WindowText), disabledText);
        QCOMPARE(palette.color(QPalette::Disabled, QPalette::ButtonText), disabledText);

        for (int index = 0; index < QPalette::NColorRoles; ++index) {
            const auto role = static_cast<QPalette::ColorRole>(index);
            if (role == QPalette::NoRole) {
                continue;
            }
            QCOMPARE(palette.color(QPalette::Inactive, role), palette.color(QPalette::Active, role));
            if (role == QPalette::Text || role == QPalette::WindowText || role == QPalette::ButtonText) {
                continue;
            }
            QCOMPARE(palette.color(QPalette::Disabled, role), palette.color(QPalette::Active, role));
        }
    }

    QString grabDirectory() const
    {
        const QString fromEnvironment = qEnvironmentVariable("CIMPLENOTE_ARTIFACT_DIR");
        if (!fromEnvironment.isEmpty()) {
            return fromEnvironment;
        }
        return QDir::temp().filePath(QStringLiteral("cimplenote-theme"));
    }

    void saveGrab(QWidget &window, const QString &fileName) const
    {
        const QString directory = grabDirectory();
        QVERIFY2(QDir().mkpath(directory), "FAIL could not create the theme grab directory");
        const QPixmap grab = window.grab();
        QVERIFY2(!grab.isNull(), "FAIL grab() returned a null pixmap");
        const QString path = QDir(directory).filePath(fileName);
        QVERIFY2(grab.save(path, "PNG"), "FAIL could not save theme grab PNG");
        const QFileInfo saved(path);
        QVERIFY2(saved.exists() && saved.size() > qint64{0}, "FAIL theme grab PNG is empty");
        qInfo().noquote() << "saved" << path;
    }

private slots:
    void initTestCase();
    void paletteMatchesLockedTable_data();
    void paletteMatchesLockedTable();
    void liveSwitchKeepsDocumentAndIsFast();
    void mutedIconStrokeFollowsScheme();
    void largeDocumentFormatsFollowTheme();
};

void ThemeTest::initTestCase()
{
    QApplication::setStyle("Fusion");
}

void ThemeTest::paletteMatchesLockedTable_data()
{
    QTest::addColumn<int>("scheme");
    QTest::newRow("light") << static_cast<int>(Qt::ColorScheme::Light);
    QTest::newRow("dark") << static_cast<int>(Qt::ColorScheme::Dark);
    QTest::newRow("unknown") << static_cast<int>(Qt::ColorScheme::Unknown);
}

void ThemeTest::paletteMatchesLockedTable()
{
    QFETCH(int, scheme);
    const auto requested = static_cast<Qt::ColorScheme>(scheme);
    const Qt::ColorScheme expected =
        requested == Qt::ColorScheme::Dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light;
    assertExactPalette(Theme::paletteFor(requested), expected);
}

void ThemeTest::liveSwitchKeepsDocumentAndIsFast()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(tabBar != nullptr);
    const int originalTabIndex = tabBar->currentIndex();
    const int originalTabCount = tabBar->count();
    QVERIFY(editor->isVisible());

    editor->insertPlainText(QStringLiteral("theme switch"));
    QTextCursor cursor = editor->textCursor();
    cursor.setPosition(5);
    editor->setTextCursor(cursor);
    QCOMPARE(editor->toPlainText(), QStringLiteral("theme switch"));
    QCOMPARE(editor->textCursor().position(), 5);
    QVERIFY(editor->document()->isUndoAvailable());
    QTextDocument *document = editor->document();
    QVERIFY(document != nullptr);

    auto *previewAction = window.findChild<QAction *>(QStringLiteral("previewAction"));
    QVERIFY(previewAction != nullptr);
    previewAction->setChecked(true);
    QCoreApplication::processEvents();
    auto *preview = window.findChild<QWidget *>(QStringLiteral("markdownPreview"));
    QVERIFY(preview != nullptr);
    QVERIFY(preview->isVisible());

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_theme_light.png"));
    assertRenderedScheme(window, Qt::ColorScheme::Light);
    QCOMPARE(tabBar->currentIndex(), originalTabIndex);
    QCOMPARE(tabBar->count(), originalTabCount);
    QVERIFY(editor->isVisible());

    QElapsedTimer timer;
    timer.start();
    Theme::apply(Qt::ColorScheme::Dark);
    const qint64 darkNs = timer.nsecsElapsed();
    assertExactPalette(QApplication::palette(), Qt::ColorScheme::Dark);
    const QPalette darkPalette = Theme::paletteFor(Qt::ColorScheme::Dark);
    QCOMPARE(editor->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(editor->palette().color(QPalette::Text), darkPalette.color(QPalette::Text));
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(shell != nullptr);
    QVERIFY(sidebar != nullptr);
    QCOMPARE(titleRow->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(shell->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(sidebar->palette().color(QPalette::AlternateBase),
             darkPalette.color(QPalette::AlternateBase));
    QCOMPARE(editor->toPlainText(), QStringLiteral("theme switch"));
    QCOMPARE(editor->textCursor().position(), 5);
    QCOMPARE(editor->document(), document);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->currentIndex(), originalTabIndex);
    QCOMPARE(tabBar->count(), originalTabCount);
    QVERIFY(editor->isVisible());
    saveGrab(window, QStringLiteral("tst_theme_dark.png"));
    assertRenderedScheme(window, Qt::ColorScheme::Dark);
    QCOMPARE(tabBar->currentIndex(), originalTabIndex);
    QCOMPARE(tabBar->count(), originalTabCount);
    QVERIFY(editor->isVisible());

    timer.restart();
    Theme::apply(Qt::ColorScheme::Light);
    const qint64 lightNs = timer.nsecsElapsed();
    assertExactPalette(QApplication::palette(), Qt::ColorScheme::Light);
    const QPalette lightPalette = Theme::paletteFor(Qt::ColorScheme::Light);
    QCOMPARE(editor->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(editor->palette().color(QPalette::Text), lightPalette.color(QPalette::Text));
    QCOMPARE(titleRow->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(shell->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(sidebar->palette().color(QPalette::AlternateBase),
             lightPalette.color(QPalette::AlternateBase));
    QCoreApplication::processEvents();
    assertRenderedScheme(window, Qt::ColorScheme::Light);

    QCOMPARE(editor->toPlainText(), QStringLiteral("theme switch"));
    QCOMPARE(editor->textCursor().position(), 5);
    QCOMPARE(editor->document(), document);
    QVERIFY(editor->document()->isUndoAvailable());
    editor->undo();
    QCOMPARE(editor->toPlainText(), QStringLiteral(""));
    QVERIFY(editor->document()->isRedoAvailable());
    editor->redo();
    QCOMPARE(editor->toPlainText(), QStringLiteral("theme switch"));

    const qint64 darkMs = darkNs / 1000000;
    const qint64 lightMs = lightNs / 1000000;
    std::fprintf(stdout,
                 "cimplenote-theme-log darkNs=%lld lightNs=%lld darkMs=%lld lightMs=%lld\n",
                 static_cast<long long>(darkNs),
                 static_cast<long long>(lightNs),
                 static_cast<long long>(darkMs),
                 static_cast<long long>(lightMs));
    std::fflush(stdout);

#if defined(Q_OS_LINUX)
    QVERIFY2(darkNs < 16000000,
             qPrintable(QStringLiteral("Dark theme switch took %1 ns").arg(darkNs)));
    QVERIFY2(lightNs < 16000000,
             qPrintable(QStringLiteral("Light theme switch took %1 ns").arg(lightNs)));
#else
    QVERIFY2(darkNs < 50000000,
             qPrintable(QStringLiteral("Dark theme switch took %1 ns").arg(darkNs)));
    QVERIFY2(lightNs < 50000000,
             qPrintable(QStringLiteral("Light theme switch took %1 ns").arg(lightNs)));
#endif
}

void ThemeTest::mutedIconStrokeFollowsScheme()
{
    const bool restoreDark =
        QApplication::palette().color(QPalette::Active, QPalette::Window)
        == Theme::paletteFor(Qt::ColorScheme::Dark).color(QPalette::Active, QPalette::Window);

    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    auto *sidebarOpenButton = window.findChild<QToolButton *>(QStringLiteral("sidebarOpenButton"));
    auto *sidebarCloseButton = window.findChild<QToolButton *>(QStringLiteral("sidebarCloseButton"));
    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    QVERIFY2(newTabButton != nullptr, "newTabButton");
    QVERIFY2(sidebarOpenButton != nullptr, "sidebarOpenButton");
    QVERIFY2(sidebarCloseButton != nullptr, "sidebarCloseButton");
    QVERIFY2(menuButton != nullptr, "menuButton");

    const struct {
        Qt::ColorScheme scheme;
        const char *strokeName;
    } cases[] = {
        {Qt::ColorScheme::Light, "#626973"},
        {Qt::ColorScheme::Dark, "#a1a8b0"},
    };

    for (const auto &row : cases) {
        Theme::apply(row.scheme);
        QCoreApplication::processEvents();

        const QPalette palette = Theme::paletteFor(row.scheme);
        QCOMPARE(Theme::mutedIconStroke(palette).name(), QLatin1String(row.strokeName));

        const QColor muted = Theme::mutedIconStroke(palette);
        const QColor buttonText = palette.color(QPalette::Active, QPalette::ButtonText);
        const QColor disabledText = palette.color(QPalette::Disabled, QPalette::ButtonText);

        const struct {
            QToolButton *button;
            const char *objectName;
            const char *path;
        } mutedButtons[] = {
            {newTabButton, "newTabButton", ":/icons/plus.svg"},
            {sidebarOpenButton, "sidebarOpenButton", ":/icons/panel-left.svg"},
            {sidebarCloseButton, "sidebarCloseButton", ":/icons/panel-left-close.svg"},
        };
        for (const auto &icon : mutedButtons) {
            assertButtonIconStroke(icon.button, QLatin1String(icon.objectName),
                                   QLatin1String(icon.path), muted, QIcon::Normal);
            const QPixmap full = Icons::stroke(QLatin1String(icon.path), 16, buttonText);
            const qreal dpr = full.devicePixelRatio();
            const QPixmap got =
                icon.button->icon().pixmap(QSize(16, 16), dpr, QIcon::Normal);
            QVERIFY2(got.toImage() != full.toImage(),
                     qPrintable(QStringLiteral("%1 %2 QIcon::Normal equals ButtonText %3")
                                    .arg(QLatin1String(icon.objectName), QLatin1String(icon.path),
                                         buttonText.name())));
            assertButtonIconStroke(icon.button, QLatin1String(icon.objectName),
                                   QLatin1String(icon.path), disabledText, QIcon::Disabled);
        }

        assertButtonIconStroke(menuButton, QStringLiteral("menuButton"),
                               QStringLiteral(":/icons/menu.svg"), buttonText, QIcon::Normal);

        const QColor frame = Theme::frameBg(palette);
        const QColor light = palette.color(QPalette::Active, QPalette::Light);
        const QColor midlight = palette.color(QPalette::Active, QPalette::Midlight);
        QVERIFY2(wcagContrast(muted, frame) >= 3.0,
                 qPrintable(QStringLiteral("mutedIconStroke %1 on frameBg %2 contrast %3")
                                .arg(muted.name(), frame.name())
                                .arg(wcagContrast(muted, frame))));
        QVERIFY2(wcagContrast(muted, light) >= 3.0,
                 qPrintable(QStringLiteral("mutedIconStroke %1 on Light %2 contrast %3")
                                .arg(muted.name(), light.name())
                                .arg(wcagContrast(muted, light))));
        QVERIFY2(wcagContrast(muted, midlight) >= 3.0,
                 qPrintable(QStringLiteral("mutedIconStroke %1 on Midlight %2 contrast %3")
                                .arg(muted.name(), midlight.name())
                                .arg(wcagContrast(muted, midlight))));
    }

    Theme::apply(restoreDark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
}

void ThemeTest::largeDocumentFormatsFollowTheme()
{
    MainWindow window;
    window.resize(800, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    QPlainTextEdit *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QString body = QStringLiteral("# Heading\n`code`\n");
    body += QString(35000, QLatin1Char('x'));
    editor->setPlainText(body);
    QVERIFY(editor->document()->characterCount() > 35000);

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    Theme::apply(Qt::ColorScheme::Dark);
    QCoreApplication::processEvents();

    const QPalette dark = Theme::paletteFor(Qt::ColorScheme::Dark);
    const QColor text = dark.color(QPalette::Active, QPalette::Text);
    const QColor codeFill = dark.color(QPalette::Active, QPalette::AlternateBase);
    QTextDocument *doc = editor->document();
    QVERIFY(QTest::qWaitFor(
        [&]() {
            const QTextBlock heading = doc->firstBlock();
            const QTextBlock code = heading.isValid() ? heading.next() : QTextBlock();
            if (!heading.isValid() || heading.layout() == nullptr || !code.isValid()
                || code.layout() == nullptr) {
                return false;
            }
            bool headingOk = false;
            bool codeOk = false;
            for (const QTextLayout::FormatRange &range : heading.layout()->formats()) {
                if (range.format.fontWeight() >= QFont::DemiBold
                    && range.format.foreground().color() == text) {
                    headingOk = true;
                }
            }
            for (const QTextLayout::FormatRange &range : code.layout()->formats()) {
                if (range.format.background().color() == codeFill) {
                    codeOk = true;
                }
            }
            return headingOk && codeOk;
        },
        2000));
}

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
