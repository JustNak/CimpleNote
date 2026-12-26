#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLatin1String>
#include <QPalette>
#include <QPlainTextEdit>
#include <QString>
#include <QTabBar>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QWidget>

#include <cstdio>

namespace {

QColor hexColor(const char *hex)
{
    return QColor(QLatin1String(hex));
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

    editor->insertPlainText(QStringLiteral("theme switch"));
    QTextCursor cursor = editor->textCursor();
    cursor.setPosition(5);
    editor->setTextCursor(cursor);
    QCOMPARE(editor->toPlainText(), QStringLiteral("theme switch"));
    QCOMPARE(editor->textCursor().position(), 5);
    QVERIFY(editor->document()->isUndoAvailable());
    QTextDocument *document = editor->document();
    QVERIFY(document != nullptr);

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_theme_light.png"));

    QElapsedTimer timer;
    timer.start();
    Theme::apply(Qt::ColorScheme::Dark);
    const qint64 darkNs = timer.nsecsElapsed();
    assertExactPalette(QApplication::palette(), Qt::ColorScheme::Dark);
    const QPalette darkPalette = Theme::paletteFor(Qt::ColorScheme::Dark);
    QCOMPARE(editor->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(editor->palette().color(QPalette::Text), darkPalette.color(QPalette::Text));
    auto *titleRow = window.findChild<QWidget *>(QStringLiteral("titleRow"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    auto *shell = window.findChild<QWidget *>(QStringLiteral("shell"));
    auto *sidebar = window.findChild<QWidget *>(QStringLiteral("sidebar"));
    QVERIFY(titleRow != nullptr);
    QVERIFY(tabBar != nullptr);
    QVERIFY(shell != nullptr);
    QVERIFY(sidebar != nullptr);
    QCOMPARE(titleRow->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(tabBar->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(shell->palette().color(QPalette::Base), darkPalette.color(QPalette::Base));
    QCOMPARE(sidebar->palette().color(QPalette::AlternateBase),
             darkPalette.color(QPalette::AlternateBase));
    QCOMPARE(editor->toPlainText(), QStringLiteral("theme switch"));
    QCOMPARE(editor->textCursor().position(), 5);
    QCOMPARE(editor->document(), document);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_theme_dark.png"));

    timer.restart();
    Theme::apply(Qt::ColorScheme::Light);
    const qint64 lightNs = timer.nsecsElapsed();
    assertExactPalette(QApplication::palette(), Qt::ColorScheme::Light);
    const QPalette lightPalette = Theme::paletteFor(Qt::ColorScheme::Light);
    QCOMPARE(editor->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(editor->palette().color(QPalette::Text), lightPalette.color(QPalette::Text));
    QCOMPARE(titleRow->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(tabBar->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(shell->palette().color(QPalette::Base), lightPalette.color(QPalette::Base));
    QCOMPARE(sidebar->palette().color(QPalette::AlternateBase),
             lightPalette.color(QPalette::AlternateBase));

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

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
