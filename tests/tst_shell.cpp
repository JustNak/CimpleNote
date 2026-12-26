#include "MainWindow.h"
#include "TabButton.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLayoutItem>
#include <QListWidget>
#include <QMargins>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScopeGuard>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QStatusBar>
#include <QToolButton>
#include <QWidget>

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
    auto *menuButton = qobject_cast<QToolButton *>(row->itemAt(0)->widget());
    QVERIFY(menuButton != nullptr);
    QCOMPARE(menuButton->objectName(), QStringLiteral("menuButton"));
    QCOMPARE(menuButton, window.findChild<QToolButton *>(QStringLiteral("menuButton")));

    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    QVERIFY(newTabButton != nullptr);
    QVERIFY(newTabButton->parentWidget() == titleRow);

    const QList<QToolButton *> tools = titleRow->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly);
    for (QToolButton *button : tools) {
        QVERIFY(button == menuButton || button == newTabButton);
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
    QTest::mouseClick(menuButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    QCOMPARE(sidebar->width(), 220);
    QTest::mouseClick(menuButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(!sidebar->isVisible());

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
    QCOMPARE(closeTabAction->shortcut(), QKeySequence::Close);
    QCOMPARE(actions.at(6), quitAction);
    QCOMPARE(quitAction->text(), QStringLiteral("Quit"));
    QCOMPARE(quitAction->shortcut(), QKeySequence::Quit);

    auto *editor = window.findChild<QPlainTextEdit *>(QStringLiteral("editor"));
    QVERIFY(editor != nullptr);
    QVERIFY(!editor->document()->isModified());
    QVERIFY(!saveAction->isEnabled());
    QTest::keyClicks(editor, QStringLiteral("notes"));
    QVERIFY(editor->document()->isModified());
    QVERIFY(saveAction->isEnabled());

    QTest::mouseClick(menuButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    auto *sidebarNewTab = window.findChild<QWidget *>(QStringLiteral("sidebarNewTab"));
    QVERIFY(sidebarNewTab != nullptr);
    QTest::mouseClick(sidebarNewTab, Qt::LeftButton);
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
    auto *stack = content->findChild<QStackedWidget *>(QStringLiteral("editorStack"));
    QVERIFY(stack != nullptr);
    QCOMPARE(stack->objectName(), QStringLiteral("editorStack"));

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

    auto *button = tabButtonAt(tabBar, 0);
    QVERIFY(button != nullptr);
    QCOMPARE(button->size(), QSize(16, 16));
}

void ShellTest::tooltipsAndSaveEnabled()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window, 5000));

    auto *menuButton = window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto *newTabButton = window.findChild<QToolButton *>(QStringLiteral("newTabButton"));
    auto *tabBar = window.findChild<QTabBar *>(QStringLiteral("tabBar"));
    QVERIFY(menuButton != nullptr);
    QVERIFY(newTabButton != nullptr);
    QVERIFY(tabBar != nullptr);
    QCOMPARE(menuButton->toolTip(), QStringLiteral("Menu"));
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
    QVERIFY(menuButton != nullptr);
    QVERIFY(sidebar != nullptr);
    QVERIFY(!sidebar->isVisible());

    Theme::apply(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_light.png"));
    QTest::mouseClick(menuButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_sidebar_light.png"));
    QTest::mouseClick(menuButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(!sidebar->isVisible());

    Theme::apply(Qt::ColorScheme::Dark);
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_dark.png"));
    QTest::mouseClick(menuButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(sidebar->isVisible());
    QTest::mouseMove(active, QPoint(24, 40));
    QCoreApplication::processEvents();
    saveGrab(window, QStringLiteral("tst_shell_sidebar_dark.png"));
}

QTEST_MAIN(ShellTest)
#include "tst_shell.moc"
