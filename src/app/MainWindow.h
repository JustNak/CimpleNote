#ifndef CIMPLENOTE_MAINWINDOW_H
#define CIMPLENOTE_MAINWINDOW_H

#include <QList>
#include <QMainWindow>
#include <QString>

class Document;
class MarkdownHighlighter;
class QAction;
class QCloseEvent;
class QEvent;
class QHBoxLayout;
class QListWidget;
class QResizeEvent;
class QMenu;
class QMouseEvent;
class QPlainTextEdit;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTextBrowser;
class QTimer;
class QToolButton;
class QUrl;
class QWidget;
class TabButton;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);

    bool loadFromPath(const QString &path, QString *error = nullptr);
    bool saveToPath(const QString &path, QString *error = nullptr);
    QString sizeModeNotice() const;
    int undoLimit() const;
    bool highlightingEnabled() const;
    QString documentPath() const;
    bool previewAllowsUrl(const QUrl &url) const;
    void openPreviewAnchor(const QUrl &url);

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    enum class LinuxDesktop {
        Kde,
        Gnome,
        Tiler
    };

    struct TabSession {
        QPlainTextEdit *editor = nullptr;
        Document *document = nullptr;
        TabButton *button = nullptr;
        MarkdownHighlighter *highlighter = nullptr;
        mutable qint64 utf8ByteCache = -1;
        mutable int utf8Revision = -1;
    };

    void setupWindowChrome();
    void setupShell();
    void setupActions();
    void setupSidebarActions();
    void setupLinuxControls(QHBoxLayout *row);
    void applyIcons();
    void setSidebarVisible(bool visible);
    void syncTitleChrome();
    void updateMinimumWindowWidth();
    int sidebarMaxWidth() const;
    int clampedSidebarWidth(int width) const;
    void applySidebarWidth(int width, bool remember);
    void clampSidebarToBounds();
    void setPreviewVisible(bool visible);
    void renderPreview();
    void applyPreviewTheme();
    void applyPreviewDocument();
    void applyPreviewSurfaceFill();
    QString previewStyleSheet() const;
    QString previewChromeKey() const;
    QString previewBodyHtml() const;
    qint64 editorUtf8Bytes(int index) const;
    void syncSidebar();
    void applyTitleRowInsets();
    void updateResizeFrame();
    void newTab();
    void openFile();
    void saveFile();
    void saveFileAs();
    void closeCurrentTab();
    void nextTab();
    void previousTab();
    void onTabMoved(int from, int to);
    void onCurrentTabChanged(int index);
    void onEditorTextChanged();
    void onModificationChanged();
    void closeTabAt(int index, bool promptIfModified);
    bool promptToSaveTab(int index);
    void attachTabButton(int index);
    void applyEditorPolicy(int index);
    void updateTabTitle(int index);
    void updateWindowTitle();
    void updateSaveEnabled();
    void syncEditorName();
    QString chooseFile(bool save);
    QPlainTextEdit *createEditor();
    QPlainTextEdit *currentEditor() const;
    Document *currentDocument() const;
    int currentIndex() const;
    int indexOfPath(const QString &path) const;
    int indexOfEditor(const QPlainTextEdit *editor) const;
    QByteArray editorBytes(int index) const;
    QString noteTitle(int index) const;
    bool tabIsEmptyUntitled(int index) const;
    bool tabIsFast(int index) const;
    bool currentTabIsFast() const;
    void syncFastMode(int index);
    LinuxDesktop detectLinuxDesktop() const;

    QWidget *m_shell = nullptr;
    QWidget *m_titleRow = nullptr;
    QWidget *m_dragRegion = nullptr;
    QWidget *m_resizeFrame = nullptr;
    QWidget *m_sidebar = nullptr;
    QWidget *m_sidebarResizeHandle = nullptr;
    QWidget *m_editorSurface = nullptr;
    QWidget *m_sidebarHeaderGap = nullptr;
    QListWidget *m_sidebarList = nullptr;
    QTabBar *m_tabBar = nullptr;
    QSplitter *m_splitter = nullptr;
    QStackedWidget *m_editorStack = nullptr;
    QTextBrowser *m_preview = nullptr;
    QTimer *m_previewTimer = nullptr;
    QToolButton *m_sidebarOpenButton = nullptr;
    QToolButton *m_menuButton = nullptr;
    QToolButton *m_sidebarCloseButton = nullptr;
    QToolButton *m_newTabButton = nullptr;
    QMenu *m_menu = nullptr;
    QAction *m_newTabAction = nullptr;
    QAction *m_openAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_saveAsAction = nullptr;
    QAction *m_closeTabAction = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_previewAction = nullptr;
    QString m_previewBody;
    QString m_previewChromeKey;
    QString m_previewAppliedHtml;
    QList<TabSession> m_tabs;
    LinuxDesktop m_linuxDesktop = LinuxDesktop::Kde;
    bool m_linuxIntegrated = false;
    int m_sidebarWidth = 220;
};

#endif
