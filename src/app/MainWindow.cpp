#include "MainWindow.h"

#include "Icons.h"
#include "MarkdownHighlighter.h"
#include "TabButton.h"
#include "Theme.h"
#include "../core/Document.h"
#include "../markdown/MarkdownEngine.h"
#include "../storage/FileLoader.h"
#include "../storage/SafeWrite.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QChildEvent>
#include <QCloseEvent>
#include <QColor>
#include <QCursor>
#include <QDesktopServices>
#include <QEvent>
#include <QHoverEvent>
#include <QFileDialog>
#include <QPointer>
#include <QFileInfo>
#include <QFrame>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QList>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QRegion>
#include <QSet>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSplitterHandle>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTabBar>
#include <QBrush>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextTable>
#include <QTextTableFormat>
#include <QTimer>
#include <QVariant>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QPalette>
#include <QWindow>
#include <QtGlobal>
#include <QtMath>

#include <functional>
#include <string>
#include <string_view>

namespace {

constexpr int kSidebarDefaultWidth = 220;
constexpr int kSidebarMinWidth = 180;
constexpr int kSidebarMaxCap = 360;
constexpr int kChromeGutter = 24;
constexpr int kMinEditorClosed = 320;
constexpr int kMinEditorPreview = 401;
constexpr int kSidebarIconRole = Qt::UserRole + 1;

int titleRowHeight()
{
#ifdef Q_OS_MACOS
    return 32;
#else
    return 36;
#endif
}

QList<QKeySequence> shortcutsWithPreferred(const QKeySequence &preferred,
                                           QKeySequence::StandardKey standard)
{
    QList<QKeySequence> sequences;
    sequences.append(preferred);
    const QList<QKeySequence> platform = QKeySequence::keyBindings(standard);
    for (const QKeySequence &seq : platform) {
        if (!sequences.contains(seq)) {
            sequences.append(seq);
        }
    }
    return sequences;
}

void applyPreviewHairlines(QTextFrame *frame, const QColor &midlight)
{
    if (frame == nullptr) {
        return;
    }
    if (auto *table = qobject_cast<QTextTable *>(frame)) {
        QTextTableFormat format = table->format();
        format.setBorder(1);
        format.setBorderBrush(QBrush(midlight));
        format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        table->setFormat(format);
    } else if (frame->parentFrame() != nullptr) {
        QTextFrameFormat format = frame->frameFormat();
        if (format.leftMargin() > 0 || format.border() > 0) {
            format.setBorder(1);
            format.setBorderBrush(QBrush(midlight));
            format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
            frame->setFrameFormat(format);
        }
    }
    const QList<QTextFrame *> children = frame->childFrames();
    for (QTextFrame *child : children) {
        applyPreviewHairlines(child, midlight);
    }
}

QString sidebarFileIconName(const QString &path)
{
    if (path.isEmpty()) {
        return QStringLiteral("file-text");
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("md") || ext == QLatin1String("markdown")
        || ext == QLatin1String("mdown") || ext == QLatin1String("mkd")) {
        return QStringLiteral("file-code");
    }
    return QStringLiteral("file-text");
}

QIcon sidebarFileIcon(const QString &name)
{
    if (name == QLatin1String("file-code")) {
        return Icons::fileCode();
    }
    return Icons::fileText();
}

QString sidebarFileIconPath(const QString &name)
{
    if (name == QLatin1String("file-code")) {
        return QStringLiteral(":/icons/file-code.svg");
    }
    return QStringLiteral(":/icons/file-text.svg");
}

QString untitledTitle()
{
    return QStringLiteral("Untitled");
}

QString windowTitleFor(const QString &noteTitle)
{
    return noteTitle + QStringLiteral(" - CimpleNote");
}

QString firstNonEmptyLine(const QString &text)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            return trimmed;
        }
    }
    return untitledTitle();
}

class TitleRow : public QWidget
{
public:
    explicit TitleRow(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("titleRow"));
        setFixedHeight(titleRowHeight());
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::frameBg(palette()));
    }
};

class Shell : public QWidget
{
public:
    explicit Shell(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("shell"));
        setAutoFillBackground(false);
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setAttribute(Qt::WA_StyledBackground, false);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::frameBg(palette()));
    }
};

class PanelClip : public QWidget
{
public:
    explicit PanelClip(QWidget *parent)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAutoFillBackground(false);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF bounds = QRectF(rect());
        QPainterPath corners;
        corners.setFillRule(Qt::OddEvenFill);
        corners.addRect(bounds);
        corners.addRoundedRect(bounds, 10.0, 10.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Theme::frameBg(palette()));
        painter.drawPath(corners);

        QPen pen(Theme::surfaceBorder(palette()));
        pen.setWidthF(1.0);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5), 9.5, 9.5);
    }
};

class FloatingPanel : public QWidget
{
public:
    FloatingPanel(const QString &name, QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(name);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
        m_clip = new PanelClip(this);
        m_clip->raise();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.fillRect(rect(), Theme::frameBg(palette()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(Theme::surfaceBg(palette()));
        painter.drawRoundedRect(QRectF(rect()), 10.0, 10.0);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        m_clip->setGeometry(rect());
        m_clip->raise();
    }

    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        m_clip->raise();
    }

    bool event(QEvent *event) override
    {
        const bool handled = QWidget::event(event);
        if (m_clip != nullptr
            && (event->type() == QEvent::ChildAdded || event->type() == QEvent::ChildPolished)) {
            m_clip->raise();
        }
        return handled;
    }

private:
    PanelClip *m_clip = nullptr;
};

class EditorSplitterHandle : public QSplitterHandle
{
public:
    EditorSplitterHandle(Qt::Orientation orientation, QSplitter *parent)
        : QSplitterHandle(orientation, parent)
    {
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::surfaceBorder(palette()));
    }
};

class EditorSplitter : public QSplitter
{
public:
    explicit EditorSplitter(QWidget *parent)
        : QSplitter(Qt::Horizontal, parent)
    {
        setObjectName(QStringLiteral("editorSplitter"));
        setHandleWidth(1);
        setChildrenCollapsible(false);
        setOpaqueResize(true);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
    }

protected:
    QSplitterHandle *createHandle() override
    {
        return new EditorSplitterHandle(orientation(), this);
    }
};

class SafePreviewBrowser : public QTextBrowser
{
public:
    explicit SafePreviewBrowser(QWidget *parent = nullptr)
        : QTextBrowser(parent)
    {
        setSearchPaths({});
    }

    QVariant loadResource(int, const QUrl &) override
    {
        return {};
    }
};

class SidebarPane : public QWidget
{
public:
    explicit SidebarPane(QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("sidebar"));
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::frameBg(palette()));
    }
};

class DragRegion : public QWidget
{
public:
    explicit DragRegion(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("dragRegion"));
        setMinimumWidth(48);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setAttribute(Qt::WA_Hover, true);
    }

    void setTiler(bool tiler)
    {
        m_tiler = tiler;
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            if (QWindow *handle = window()->windowHandle()) {
                handle->startSystemMove();
            }
            event->accept();
            return;
        }
        event->ignore();
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton || m_tiler) {
            event->ignore();
            return;
        }
        if (window()->isMaximized()) {
            window()->showNormal();
        } else {
            window()->showMaximized();
        }
        event->accept();
    }

private:
    bool m_tiler = false;
};

class NoteTabBar : public QTabBar
{
public:
    explicit NoteTabBar(QWidget *parent = nullptr)
        : QTabBar(parent)
    {
        setObjectName(QStringLiteral("tabBar"));
        setDrawBase(false);
        setExpanding(false);
        setDocumentMode(true);
        setMovable(true);
        setTabsClosable(true);
        setUsesScrollButtons(true);
        setElideMode(Qt::ElideRight);
        QFont chrome = QApplication::font();
        chrome.setPixelSize(12);
        setFont(chrome);
        setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        setFixedHeight(titleRowHeight());
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover, true);
        connect(this, &QTabBar::tabMoved, this, [this](int from, int to) {
            m_pressedIndex = movedIndex(from, to, m_pressedIndex);
        });
    }

    QSize minimumSizeHint() const override
    {
        return QSize(80, titleRowHeight());
    }

protected:
    QSize tabSizeHint(int index) const override
    {
        return QSize(qBound(80, titleAdvance(tabText(index)) + 46, 200), titleRowHeight());
    }

    QSize minimumTabSizeHint(int index) const override
    {
        return tabSizeHint(index);
    }

    void tabLayoutChange() override
    {
        QTabBar::tabLayoutChange();
        layoutTabButtons();
        update();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_pressedIndex = tabAt(event->position().toPoint());
            m_lastPos = event->position().toPoint();
            m_pressPos = m_lastPos;
            m_dragging = false;
            if (m_pressedIndex >= 0) {
                m_grabOffsetX = m_lastPos.x() - tabRect(m_pressedIndex).x();
            }
        }
        QTabBar::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int hoverBefore = tabAt(m_lastPos);
        m_lastPos = event->position().toPoint();
        const Qt::MouseButtons buttons = event->buttons() | QApplication::mouseButtons();
        if (m_pressedIndex >= 0 && (buttons & Qt::LeftButton)
            && (m_lastPos - m_pressPos).manhattanLength()
                > QApplication::startDragDistance()) {
            m_dragging = true;
        }
        QTabBar::mouseMoveEvent(event);
        hideMovingTabOverlay();
        if (m_dragging) {
            layoutTabButtons();
            update();
            return;
        }
        if (tabAt(m_lastPos) != hoverBefore) {
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QTabBar::mouseReleaseEvent(event);
        if (event->button() != Qt::LeftButton) {
            return;
        }
        m_pressedIndex = -1;
        m_dragging = false;
        hideMovingTabOverlay();
        layoutTabButtons();
        update();
    }

    void childEvent(QChildEvent *event) override
    {
        QTabBar::childEvent(event);
        if (event->removed()) {
            // ~QObject can emit ChildRemoved after the QWidget part is gone,
            // so qobject_cast<QWidget *> is null. Match the raw pointer.
            QObject *child = event->child();
            m_hiddenByDrag.remove(child);
            if (static_cast<QObject *>(m_movingOverlay.data()) == child) {
                m_movingOverlay.clear();
            }
            return;
        }
        // ChildAdded runs from QWidget's constructor, so qobject_cast still
        // sees a plain QWidget. Identify the overlay only after polish.
        if (!event->polished()) {
            return;
        }
        auto *widget = qobject_cast<QWidget *>(event->child());
        if (!isMovingTabOverlay(widget)) {
            return;
        }
        m_movingOverlay = widget;
        widget->installEventFilter(this);
        widget->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        if (widget->isVisible()) {
            widget->hide();
        }
    }

    bool event(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::HoverMove: {
            const auto *hover = static_cast<const QHoverEvent *>(event);
            if (tabAt(hover->position().toPoint()) != tabAt(hover->oldPos())) {
                update();
            }
            break;
        }
        case QEvent::HoverEnter:
        case QEvent::HoverLeave:
        case QEvent::Leave:
        case QEvent::Enter:
            update();
            break;
        default:
            break;
        }
        return QTabBar::event(event);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show || event->type() == QEvent::ShowToParent) {
            auto *widget = qobject_cast<QWidget *>(watched);
            if (isMovingTabOverlay(widget)) {
                widget->hide();
                return true;
            }
        }
        if (auto *button = qobject_cast<QAbstractButton *>(watched)) {
            if (button->objectName() == QLatin1String("tabButton")) {
                switch (event->type()) {
                case QEvent::Enter:
                case QEvent::HoverEnter:
                case QEvent::Leave:
                case QEvent::HoverLeave:
                case QEvent::MouseMove:
                case QEvent::HoverMove:
                    update();
                    break;
                case QEvent::Move:
                case QEvent::Resize: {
                    const int index = indexOfTabButton(button);
                    if (index >= 0) {
                        const QRect want = slotOnTab(visualTabRect(index));
                        if (button->geometry() != want) {
                            button->setGeometry(want);
                        }
                    }
                    break;
                }
                default:
                    break;
                }
            }
        }
        return QTabBar::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const int dragIndex = draggingIndex();
        for (int index = 0; index < count(); ++index) {
            if (index == dragIndex) {
                continue;
            }
            paintTab(painter, index, tabRect(index));
        }
        if (dragIndex >= 0 && dragIndex < count()) {
            paintTab(painter, dragIndex, visualTabRect(dragIndex));
        }
    }

private:
    static QFont titleFont(QFont::Weight weight)
    {
        QFont font = QApplication::font();
        font.setPixelSize(12);
        font.setWeight(weight);
        return font;
    }

    static int movedIndex(int from, int to, int index)
    {
        if (index < 0 || from == to) {
            return index;
        }
        if (index == from) {
            return to;
        }
        const int start = qMin(from, to);
        const int end = qMax(from, to);
        if (index >= start && index <= end) {
            return index + (from < to ? -1 : 1);
        }
        return index;
    }

    int titleAdvance(const QString &text) const
    {
        return qCeil(QFontMetricsF(titleFont(QFont::Medium), this).horizontalAdvance(text));
    }

    static QRect slotOnTab(const QRect &tab)
    {
        const QRect pill = tab.adjusted(2, 4, -2, -4);
        return QRect(pill.right() + 1 - 24,
                     tab.top() + (tab.height() - 16) / 2,
                     16,
                     16);
    }

    bool isMovingTabOverlay(const QWidget *widget) const
    {
        if (widget == nullptr || widget->parentWidget() != this) {
            return false;
        }
        if (widget->isWindow()) {
            return false;
        }
        const Qt::WindowType type = widget->windowType();
        if (type == Qt::Popup || type == Qt::ToolTip || type == Qt::Dialog
            || type == Qt::Tool || type == Qt::SplashScreen) {
            return false;
        }
        if (qobject_cast<const QAbstractButton *>(widget) != nullptr) {
            return false;
        }
        if (widget->objectName() == QLatin1String("tabButton")) {
            return false;
        }
        const char *name = widget->metaObject()->className();
        return qstrcmp(name, "QMovableTabWidget") == 0 || qstrcmp(name, "QWidget") == 0;
    }

    void hideMovingTabOverlay()
    {
        if (m_movingOverlay != nullptr && !isMovingTabOverlay(m_movingOverlay)) {
            m_movingOverlay.clear();
        }
        QWidget *overlay = m_movingOverlay;
        if (overlay == nullptr) {
            const QObjectList kids = children();
            for (QObject *object : kids) {
                auto *widget = qobject_cast<QWidget *>(object);
                if (isMovingTabOverlay(widget)) {
                    overlay = widget;
                    m_movingOverlay = widget;
                    break;
                }
            }
        }
        if (overlay == nullptr || overlay->isWindow() || !isMovingTabOverlay(overlay)
            || !overlay->isVisible()) {
            return;
        }
        overlay->hide();
    }

    int hoverIndexFromPointer() const
    {
        if (m_pressedIndex >= 0) {
            return -1;
        }
        return tabAt(mapFromGlobal(QCursor::pos()));
    }

    int draggingIndex() const
    {
        if (!m_dragging || m_pressedIndex < 0 || m_pressedIndex >= count()) {
            return -1;
        }
        return m_pressedIndex;
    }

    QRect visualTabRect(int index) const
    {
        const QRect tab = tabRect(index);
        if (index != draggingIndex()) {
            return tab;
        }
        QRect visual = tab;
        visual.moveLeft(m_lastPos.x() - m_grabOffsetX);
        const QRect bounds = rect();
        if (visual.width() <= bounds.width()) {
            visual.moveLeft(qBound(bounds.left(), visual.x(),
                                   bounds.right() - visual.width() + 1));
        } else {
            visual.moveLeft(bounds.left());
        }
        return visual;
    }

    int indexOfTabButton(QWidget *button) const
    {
        for (int index = 0; index < count(); ++index) {
            if (tabButton(index, QTabBar::RightSide) == button) {
                return index;
            }
        }
        return -1;
    }

    void layoutTabButtons()
    {
        const int dragIndex = draggingIndex();
        for (int index = 0; index < count(); ++index) {
            QWidget *button = tabButton(index, QTabBar::RightSide);
            if (button == nullptr) {
                continue;
            }
            if (!button->property("noteTabBarHoverFilter").toBool()) {
                button->installEventFilter(this);
                button->setAttribute(Qt::WA_Hover, true);
                button->setMouseTracking(true);
                button->setProperty("noteTabBarHoverFilter", true);
            }
            const QRect slot = slotOnTab(visualTabRect(index));
            if (button->geometry() != slot) {
                button->setGeometry(slot);
            }
            if (dragIndex >= 0 && index != dragIndex) {
                const QRect dragVisual = visualTabRect(dragIndex);
                if (button->geometry().intersects(dragVisual)) {
                    if (button->isVisible()) {
                        button->hide();
                        m_hiddenByDrag.insert(button);
                    }
                    continue;
                }
            }
            if (m_hiddenByDrag.remove(button)) {
                button->show();
            }
        }
        if (dragIndex >= 0) {
            if (QWidget *dragButton = tabButton(dragIndex, QTabBar::RightSide)) {
                dragButton->raise();
            }
        }
    }

    void paintTab(QPainter &painter, int index, const QRect &tab) const
    {
        const QRect pill = QRect(tab.topLeft(), tab.size()).adjusted(2, 4, -2, -4);
        const bool selected = index == currentIndex() || index == draggingIndex();
        const bool hovered = !selected && index == hoverIndexFromPointer();
        if (selected || hovered) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(palette().color(QPalette::Light));
            painter.drawRoundedRect(QRectF(pill), 6.0, 6.0);
        }

        const QFont font = titleFont(selected ? QFont::Medium : QFont::Normal);
        painter.setFont(font);
        if (selected || hovered) {
            painter.setPen(palette().color(QPalette::Active, QPalette::Text));
        } else {
            painter.setPen(palette().color(QPalette::Disabled, QPalette::Text));
        }

        const int maxTitle = qMax(0, pill.width() - 42);
        QPaintDevice *device = painter.device();
        const QFontMetrics metrics(font, device != nullptr ? device : this);
        QString title = tabText(index);
        if (tab.width() >= 200) {
            title = metrics.elidedText(title, Qt::ElideRight, maxTitle);
        }
        const QRect textRect(pill.left() + 12, pill.top(), maxTitle, pill.height());
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, title);
    }

    int m_pressedIndex = -1;
    int m_grabOffsetX = 0;
    QPoint m_pressPos;
    QPoint m_lastPos;
    bool m_dragging = false;
    QPointer<QWidget> m_movingOverlay;
    QSet<QObject *> m_hiddenByDrag;
};

class SidebarTabDelegate : public QStyledItemDelegate
{
public:
    explicit SidebarTabDelegate(QObject *parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect r = opt.rect;
        const bool selected = opt.state.testFlag(QStyle::State_Selected);
        const bool hover = opt.state.testFlag(QStyle::State_MouseOver);
        if (selected || hover) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(Theme::sidebarRowBg(opt.palette));
            painter->drawRoundedRect(QRectF(r), 6.0, 6.0);
        }

        constexpr int leftPad = 8;
        constexpr int iconSize = 14;
        constexpr int iconGap = 8;
        constexpr int rightPad = 8;
        constexpr int discSize = 6;
        constexpr int discGap = 8;
        const bool modified = index.data(Qt::UserRole).toBool();
        const QString iconName = index.data(kSidebarIconRole).toString();

        const int iconX = r.x() + leftPad;
        const int iconY = r.y() + (r.height() - iconSize) / 2;
        const QColor ink = opt.palette.color(QPalette::Active, QPalette::ButtonText);
        const QPixmap glyph = Icons::stroke(sidebarFileIconPath(iconName), iconSize, ink);
        painter->drawPixmap(QRectF(iconX, iconY, iconSize, iconSize), glyph, QRectF());

        int textRight = r.x() + r.width() - rightPad;
        if (modified) {
            textRight -= discSize + discGap;
            const int discX = r.x() + r.width() - rightPad - discSize;
            const int discY = r.y() + (r.height() - discSize) / 2;
            painter->setPen(Qt::NoPen);
            painter->setBrush(opt.palette.color(QPalette::Active, QPalette::Text));
            painter->drawEllipse(QRectF(discX, discY, discSize, discSize));
        }

        const int textX = iconX + iconSize + iconGap;
        const QRect textRect(textX, r.y(), qMax(0, textRight - textX), r.height());
        QFont font = opt.font;
        font.setPixelSize(12);
        painter->setFont(font);
        painter->setPen(opt.palette.color(QPalette::Active, QPalette::Text));
        const QString text = index.data(Qt::DisplayRole).toString();
        const QString elided = QFontMetrics(font).elidedText(text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, elided);
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), 28));
        return size;
    }
};

class SidebarResizeHandle : public QWidget
{
public:
    using WidthFn = std::function<int()>;
    using SetWidthFn = std::function<void(int)>;

    explicit SidebarResizeHandle(QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("sidebarResizeHandle"));
        setFixedWidth(8);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        setCursor(Qt::SplitHCursor);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_StyledBackground, false);
        setMouseTracking(true);
        setVisible(false);
    }

    void setWidthCallbacks(WidthFn currentWidth, SetWidthFn setWidth)
    {
        m_currentWidth = std::move(currentWidth);
        m_setWidth = std::move(setWidth);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::frameBg(palette()));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton || !m_currentWidth) {
            event->ignore();
            return;
        }
        m_dragging = true;
        m_pressGlobalX = event->globalPosition().x();
        m_startWidth = m_currentWidth();
        grabMouse();
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!m_dragging || !m_setWidth) {
            event->ignore();
            return;
        }
        const int delta = qRound(event->globalPosition().x() - m_pressGlobalX);
        m_setWidth(m_startWidth + delta);
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton || !m_dragging) {
            event->ignore();
            return;
        }
        m_dragging = false;
        if (mouseGrabber() == this) {
            releaseMouse();
        }
        event->accept();
    }

private:
    WidthFn m_currentWidth;
    SetWidthFn m_setWidth;
    qreal m_pressGlobalX = 0.0;
    int m_startWidth = kSidebarDefaultWidth;
    bool m_dragging = false;
};

class LinuxCaptionButton : public QAbstractButton
{
public:
    enum class Kind {
        Minimize,
        Maximize,
        Close
    };
    enum class Shape {
        Kde,
        Gnome,
        Tiler
    };

    LinuxCaptionButton(Kind kind, Shape shape, QWidget *parent)
        : QAbstractButton(parent)
        , m_kind(kind)
        , m_shape(shape)
    {
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(24, 24);
        setCursor(Qt::ArrowCursor);
        switch (kind) {
        case Kind::Minimize:
            setObjectName(QStringLiteral("captionMinimize"));
            setToolTip(QStringLiteral("Minimize"));
            break;
        case Kind::Maximize:
            setObjectName(QStringLiteral("captionMaximize"));
            setToolTip(QStringLiteral("Maximize"));
            break;
        case Kind::Close:
            setObjectName(QStringLiteral("captionClose"));
            setToolTip(QStringLiteral("Close"));
            break;
        }
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const bool hover = underMouse();
        const bool down = isDown();
        const QPalette pal = palette();
        const bool dark = pal.color(QPalette::Window).lightness() < 128;

        if (m_shape == Shape::Gnome) {
            QColor fill = pal.color(QPalette::Text);
            qreal alpha = dark ? 0.10 : 0.08;
            if (down) {
                alpha = dark ? 0.25 : 0.22;
            } else if (hover) {
                alpha = dark ? 0.17 : 0.14;
            }
            fill.setAlphaF(static_cast<float>(alpha));
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawEllipse(bounds);
        } else if (m_shape == Shape::Tiler) {
            if (hover || down) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(pal.color(down ? QPalette::Midlight : QPalette::Light));
                painter.drawRoundedRect(bounds, 3.0, 3.0);
            }
        } else {
            if (hover || down) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(pal.color(down ? QPalette::Midlight : QPalette::Light));
                painter.drawRoundedRect(bounds, 2.0, 2.0);
            }
        }

        QPen pen(pal.color(QPalette::ButtonText));
        pen.setWidthF(m_shape == Shape::Gnome ? 1.5 : 1.2);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        const QRectF glyph = bounds.adjusted(6.0, 6.0, -6.0, -6.0);
        switch (m_kind) {
        case Kind::Minimize:
            painter.drawLine(QPointF(glyph.left(), bounds.center().y()),
                             QPointF(glyph.right(), bounds.center().y()));
            break;
        case Kind::Maximize:
            painter.drawRect(glyph);
            break;
        case Kind::Close:
            painter.drawLine(glyph.topLeft(), glyph.bottomRight());
            painter.drawLine(glyph.topRight(), glyph.bottomLeft());
            break;
        }
    }

private:
    Kind m_kind;
    Shape m_shape;
};

class ResizeFrame : public QWidget
{
public:
    explicit ResizeFrame(QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("resizeFrame"));
        setAttribute(Qt::WA_TransparentForMouseEvents, false);
        setMouseTracking(true);
    }

    void setOutline(bool outline)
    {
        m_outline = outline;
        update();
    }

    void layoutOver(QWidget *host)
    {
        if (host == nullptr) {
            return;
        }
        setGeometry(host->rect());
        QRegion region(rect());
        region -= QRect(rect().adjusted(kSide, kTop, -kSide, -kSide));
        setMask(region);
        raise();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_outline) {
            return;
        }
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::Mid));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        const Qt::Edges edges = edgesAt(event->position().toPoint());
        if (edges && window()->windowHandle()) {
            window()->windowHandle()->startSystemResize(edges);
            event->accept();
            return;
        }
        event->ignore();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        setCursor(cursorFor(edgesAt(event->position().toPoint())));
    }

private:
    Qt::Edges edgesAt(QPoint pos) const
    {
        Qt::Edges edges;
        if (pos.x() <= kSide) {
            edges |= Qt::LeftEdge;
        }
        if (pos.x() >= width() - kSide) {
            edges |= Qt::RightEdge;
        }
        if (pos.y() <= kTop) {
            edges |= Qt::TopEdge;
        }
        if (pos.y() >= height() - kSide) {
            edges |= Qt::BottomEdge;
        }
        return edges;
    }

    QCursor cursorFor(Qt::Edges edges) const
    {
        const bool left = edges.testFlag(Qt::LeftEdge);
        const bool right = edges.testFlag(Qt::RightEdge);
        const bool top = edges.testFlag(Qt::TopEdge);
        const bool bottom = edges.testFlag(Qt::BottomEdge);
        if ((left && top) || (right && bottom)) {
            return Qt::SizeFDiagCursor;
        }
        if ((right && top) || (left && bottom)) {
            return Qt::SizeBDiagCursor;
        }
        if (left || right) {
            return Qt::SizeHorCursor;
        }
        if (top || bottom) {
            return Qt::SizeVerCursor;
        }
        return Qt::ArrowCursor;
    }

    static constexpr int kSide = 6;
    static constexpr int kTop = 4;
    bool m_outline = false;
};

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("mainWindow"));
    setMinimumSize(640, 400);
    resize(1200, 760);
    setupWindowChrome();
    setupShell();
    setupActions();
    applyIcons();
    newTab();
}

void MainWindow::setupWindowChrome()
{
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    setWindowFlags(windowFlags() | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
#else
    m_linuxIntegrated = true;
    m_linuxDesktop = detectLinuxDesktop();
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
#endif
}

void MainWindow::setupShell()
{
    m_shell = new Shell(this);
    auto *root = new QVBoxLayout(m_shell);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *titleRow = new TitleRow(m_shell);
    m_titleRow = titleRow;
    auto *row = new QHBoxLayout(titleRow);
    row->setSpacing(0);
    applyTitleRowInsets();

    m_sidebarOpenButton = new QToolButton(titleRow);
    m_sidebarOpenButton->setObjectName(QStringLiteral("sidebarOpenButton"));
    m_sidebarOpenButton->setAutoRaise(true);
    m_sidebarOpenButton->setFocusPolicy(Qt::TabFocus);
    m_sidebarOpenButton->setFixedSize(24, 24);
    m_sidebarOpenButton->setIconSize(QSize(16, 16));
    m_sidebarOpenButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_sidebarOpenButton->setArrowType(Qt::NoArrow);
    row->addWidget(m_sidebarOpenButton, 0, Qt::AlignVCenter);

    m_menuButton = new QToolButton(titleRow);
    m_menuButton->setObjectName(QStringLiteral("menuButton"));
    m_menuButton->setToolTip(QStringLiteral("Menu"));
    m_menuButton->setAutoRaise(true);
    m_menuButton->setFocusPolicy(Qt::TabFocus);
    m_menuButton->setFixedSize(24, 24);
    m_menuButton->setIconSize(QSize(16, 16));
    m_menuButton->setPopupMode(QToolButton::InstantPopup);
    m_menuButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_menuButton->setArrowType(Qt::NoArrow);
    m_menuButton->setVisible(false);
    row->addWidget(m_menuButton, 0, Qt::AlignVCenter);

    m_sidebarHeaderGap = new QWidget(titleRow);
    m_sidebarHeaderGap->setObjectName(QStringLiteral("sidebarHeaderGap"));
    m_sidebarHeaderGap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_sidebarHeaderGap->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_sidebarHeaderGap->setFixedWidth(180);
    m_sidebarHeaderGap->setVisible(false);
    row->addWidget(m_sidebarHeaderGap);

    m_sidebarCloseButton = new QToolButton(titleRow);
    m_sidebarCloseButton->setObjectName(QStringLiteral("sidebarCloseButton"));
    m_sidebarCloseButton->setAutoRaise(true);
    m_sidebarCloseButton->setFocusPolicy(Qt::TabFocus);
    m_sidebarCloseButton->setFixedSize(24, 24);
    m_sidebarCloseButton->setIconSize(QSize(16, 16));
    m_sidebarCloseButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_sidebarCloseButton->setArrowType(Qt::NoArrow);
    m_sidebarCloseButton->setVisible(false);
    row->addWidget(m_sidebarCloseButton, 0, Qt::AlignVCenter);
    row->addSpacing(8);

    m_tabBar = new NoteTabBar(titleRow);
    row->addWidget(m_tabBar, 0, Qt::AlignVCenter);
    row->addSpacing(4);

    m_newTabButton = new QToolButton(titleRow);
    m_newTabButton->setObjectName(QStringLiteral("newTabButton"));
    m_newTabButton->setToolTip(QStringLiteral("New note"));
    m_newTabButton->setAutoRaise(true);
    m_newTabButton->setFocusPolicy(Qt::TabFocus);
    m_newTabButton->setFixedSize(24, 24);
    m_newTabButton->setIconSize(QSize(16, 16));
    m_newTabButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    row->addWidget(m_newTabButton, 0, Qt::AlignVCenter);

    auto *drag = new DragRegion(titleRow);
    drag->setTiler(m_linuxDesktop == LinuxDesktop::Tiler);
    m_dragRegion = drag;
    row->addWidget(drag, 1);

    if (m_linuxIntegrated) {
        setupLinuxControls(row);
    }

    auto *content = new QWidget(m_shell);
    content->setObjectName(QStringLiteral("contentRow"));
    content->setAutoFillBackground(false);
    auto *contentRow = new QHBoxLayout(content);
    contentRow->setContentsMargins(8, 0, 8, 8);
    contentRow->setSpacing(0);

    m_sidebar = new SidebarPane(content);
    m_sidebar->setFixedWidth(kSidebarDefaultWidth);
    m_sidebar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_sidebar->setAutoFillBackground(false);
    m_sidebar->setAttribute(Qt::WA_StyledBackground, false);
    m_sidebar->setVisible(false);
    auto *sidebarLayout = new QVBoxLayout(m_sidebar);
    sidebarLayout->setContentsMargins(8, 12, 8, 12);
    sidebarLayout->setSpacing(4);
    auto *heading = new QLabel(QStringLiteral("Open Notes"), m_sidebar);
    heading->setObjectName(QStringLiteral("sidebarHeading"));
    QFont headingFont = QApplication::font();
    headingFont.setPixelSize(11);
    heading->setFont(headingFont);
    sidebarLayout->addWidget(heading);
    m_sidebarList = new QListWidget(m_sidebar);
    m_sidebarList->setObjectName(QStringLiteral("sidebarTabList"));
    m_sidebarList->setFrameShape(QFrame::NoFrame);
    m_sidebarList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sidebarList->setIconSize(QSize(14, 14));
    m_sidebarList->setSpacing(2);
    m_sidebarList->setFocusPolicy(Qt::NoFocus);
    m_sidebarList->setMouseTracking(true);
    m_sidebarList->setAutoFillBackground(false);
    m_sidebarList->viewport()->setAutoFillBackground(false);
    m_sidebarList->setItemDelegate(new SidebarTabDelegate(m_sidebarList));
    sidebarLayout->addWidget(m_sidebarList, 1);
    connect(m_sidebarList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (item == nullptr || m_tabBar == nullptr) {
            return;
        }
        m_tabBar->setCurrentIndex(m_sidebarList->row(item));
    });
    connect(m_sidebarList, &QListWidget::currentRowChanged, this, [this](int listRow) {
        if (listRow < 0 || m_tabBar == nullptr || m_tabBar->currentIndex() == listRow) {
            return;
        }
        m_tabBar->setCurrentIndex(listRow);
    });

    m_editorSurface = new FloatingPanel(QStringLiteral("editorSurface"), content);
    m_editorSurface->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto *surfaceLayout = new QVBoxLayout(m_editorSurface);
    surfaceLayout->setContentsMargins(1, 1, 1, 1);
    surfaceLayout->setSpacing(0);
    m_splitter = new EditorSplitter(m_editorSurface);
    m_editorStack = new QStackedWidget(m_splitter);
    m_editorStack->setObjectName(QStringLiteral("editorStack"));
    m_editorStack->setAutoFillBackground(false);
    m_preview = new SafePreviewBrowser(m_splitter);
    m_preview->setObjectName(QStringLiteral("markdownPreview"));
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setOpenLinks(false);
    m_preview->setOpenExternalLinks(false);
    m_preview->setSearchPaths({});
    m_preview->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_preview->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_preview->document()->setDocumentMargin(0);
    {
        QFont body = QApplication::font();
        body.setPixelSize(14);
        m_preview->document()->setDefaultFont(body);
        m_preview->document()->setDefaultStyleSheet(previewStyleSheet());
    }
    m_preview->setVisible(false);
    m_splitter->addWidget(m_editorStack);
    m_splitter->addWidget(m_preview);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setCollapsible(0, false);
    m_splitter->setCollapsible(1, false);
    m_splitter->setSizes({1, 0});
    surfaceLayout->addWidget(m_splitter);
    m_previewTimer = new QTimer(this);
    m_previewTimer->setObjectName(QStringLiteral("previewDebounceTimer"));
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(120);
    connect(m_previewTimer, &QTimer::timeout, this, [this]() { renderPreview(); });
    connect(m_preview, &QTextBrowser::anchorClicked, this, &MainWindow::openPreviewAnchor);

    auto *resizeHandle = new SidebarResizeHandle(content);
    m_sidebarResizeHandle = resizeHandle;
    resizeHandle->setWidthCallbacks(
        [this]() { return m_sidebar != nullptr ? m_sidebar->width() : m_sidebarWidth; },
        [this](int width) { applySidebarWidth(width, true); });

    contentRow->addWidget(m_sidebar);
    contentRow->addWidget(m_sidebarResizeHandle);
    contentRow->addWidget(m_editorSurface, 1);
    root->addWidget(titleRow);
    root->addWidget(content, 1);
    setCentralWidget(m_shell);

    connect(m_tabBar, &QTabBar::currentChanged, this, [this](int index) { onCurrentTabChanged(index); });
    connect(m_tabBar, &QTabBar::tabMoved, this, [this](int from, int to) { onTabMoved(from, to); });

    if (m_linuxIntegrated && m_linuxDesktop != LinuxDesktop::Tiler) {
        auto *frame = new ResizeFrame(this);
        frame->setOutline(m_linuxDesktop != LinuxDesktop::Tiler);
        m_resizeFrame = frame;
    }
}

void MainWindow::setupLinuxControls(QHBoxLayout *row)
{
    const LinuxCaptionButton::Shape shape = m_linuxDesktop == LinuxDesktop::Gnome
        ? LinuxCaptionButton::Shape::Gnome
        : (m_linuxDesktop == LinuxDesktop::Tiler ? LinuxCaptionButton::Shape::Tiler
                                                 : LinuxCaptionButton::Shape::Kde);
    const int clusterPad = m_linuxDesktop == LinuxDesktop::Kde ? 4 : 8;
    row->addSpacing(clusterPad);

    if (m_linuxDesktop == LinuxDesktop::Kde) {
        auto *minimize = new LinuxCaptionButton(LinuxCaptionButton::Kind::Minimize, shape, m_titleRow);
        auto *maximize = new LinuxCaptionButton(LinuxCaptionButton::Kind::Maximize, shape, m_titleRow);
        connect(minimize, &QAbstractButton::clicked, this, [this]() { showMinimized(); });
        connect(maximize, &QAbstractButton::clicked, this, [this]() {
            if (isMaximized()) {
                showNormal();
            } else {
                showMaximized();
            }
        });
        row->addWidget(minimize, 0, Qt::AlignVCenter);
        row->addSpacing(4);
        row->addWidget(maximize, 0, Qt::AlignVCenter);
        row->addSpacing(4);
    }

    auto *closeButton = new LinuxCaptionButton(LinuxCaptionButton::Kind::Close, shape, m_titleRow);
    connect(closeButton, &QAbstractButton::clicked, this, [this]() { QWidget::close(); });
    row->addWidget(closeButton, 0, Qt::AlignVCenter);
}

void MainWindow::setupActions()
{
    m_menu = new QMenu(this);
    m_menu->setObjectName(QStringLiteral("appMenu"));
    m_menuButton->setMenu(m_menu);
    connect(m_sidebarOpenButton, &QToolButton::clicked, this, [this]() { setSidebarVisible(true); });
    connect(m_sidebarCloseButton, &QToolButton::clicked, this, [this]() { setSidebarVisible(false); });

    m_newTabAction = m_menu->addAction(QStringLiteral("New tab"));
    m_newTabAction->setObjectName(QStringLiteral("newTabAction"));
    m_newTabAction->setShortcut(QKeySequence::New);
    m_newTabAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_newTabAction);
    connect(m_newTabAction, &QAction::triggered, this, [this]() { newTab(); });
    connect(m_newTabButton, &QToolButton::clicked, m_newTabAction, &QAction::trigger);

    m_openAction = m_menu->addAction(QStringLiteral("Open\u2026"));
    m_openAction->setObjectName(QStringLiteral("openAction"));
    m_openAction->setShortcut(QKeySequence::Open);
    m_openAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_openAction);
    connect(m_openAction, &QAction::triggered, this, [this]() { openFile(); });

    m_saveAction = m_menu->addAction(QStringLiteral("Save"));
    m_saveAction->setObjectName(QStringLiteral("saveAction"));
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_saveAction);
    connect(m_saveAction, &QAction::triggered, this, [this]() { saveFile(); });

    m_saveAsAction = m_menu->addAction(QStringLiteral("Save As\u2026"));
    m_saveAsAction->setObjectName(QStringLiteral("saveAsAction"));
    m_saveAsAction->setShortcut(QKeySequence::SaveAs);
    m_saveAsAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_saveAsAction);
    connect(m_saveAsAction, &QAction::triggered, this, [this]() { saveFileAs(); });

    m_menu->addSeparator();

    m_closeTabAction = m_menu->addAction(QStringLiteral("Close tab"));
    m_closeTabAction->setObjectName(QStringLiteral("closeTabAction"));
    m_closeTabAction->setShortcuts(
        shortcutsWithPreferred(QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence::Close));
    m_closeTabAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_closeTabAction);
    connect(m_closeTabAction, &QAction::triggered, this, [this]() { closeCurrentTab(); });

    m_quitAction = m_menu->addAction(QStringLiteral("Quit"));
    m_quitAction->setObjectName(QStringLiteral("quitAction"));
    m_quitAction->setShortcuts(
        shortcutsWithPreferred(QKeySequence(Qt::CTRL | Qt::Key_Q), QKeySequence::Quit));
    m_quitAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_quitAction);
    connect(m_quitAction, &QAction::triggered, this, [this]() { close(); });

    m_previewAction = new QAction(QStringLiteral("Preview"), this);
    m_previewAction->setObjectName(QStringLiteral("previewAction"));
    m_previewAction->setCheckable(true);
    m_previewAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    m_previewAction->setShortcutContext(Qt::WindowShortcut);
    addAction(m_previewAction);
    connect(m_previewAction, &QAction::toggled, this, [this](bool on) { setPreviewVisible(on); });

    auto *toggleSidebarAction = new QAction(this);
    toggleSidebarAction->setObjectName(QStringLiteral("toggleSidebarAction"));
    toggleSidebarAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    toggleSidebarAction->setShortcutContext(Qt::WindowShortcut);
    toggleSidebarAction->setAutoRepeat(false);
    addAction(toggleSidebarAction);
    connect(toggleSidebarAction, &QAction::triggered, this, [this]() {
        setSidebarVisible(m_sidebar->isHidden());
    });
    const QString toggleTip =
        toggleSidebarAction->shortcut().toString(QKeySequence::NativeText);
    m_sidebarOpenButton->setToolTip(QStringLiteral("Expand Sidebar ") + toggleTip);
    m_sidebarCloseButton->setToolTip(QStringLiteral("Collapse Sidebar ") + toggleTip);

    auto *next = new QAction(this);
    next->setObjectName(QStringLiteral("nextTabAction"));
    next->setShortcut(QKeySequence::NextChild);
    next->setShortcutContext(Qt::ApplicationShortcut);
    addAction(next);
    connect(next, &QAction::triggered, this, [this]() { nextTab(); });

    auto *previous = new QAction(this);
    previous->setObjectName(QStringLiteral("previousTabAction"));
    previous->setShortcut(QKeySequence::PreviousChild);
    previous->setShortcutContext(Qt::ApplicationShortcut);
    addAction(previous);
    connect(previous, &QAction::triggered, this, [this]() { previousTab(); });

    m_saveAction->setEnabled(false);
}

void MainWindow::setSidebarVisible(bool visible)
{
    if (m_sidebar == nullptr) {
        return;
    }
    m_sidebar->setVisible(visible);
    if (m_sidebarResizeHandle != nullptr) {
        m_sidebarResizeHandle->setVisible(visible);
    }
    if (visible) {
        applySidebarWidth(m_sidebarWidth, false);
    }
    syncTitleChrome();
    updateMinimumWindowWidth();
}

int MainWindow::sidebarMaxWidth() const
{
    const bool previewOpen = m_preview != nullptr && !m_preview->isHidden();
    const int minEditorW = previewOpen ? kMinEditorPreview : kMinEditorClosed;
    const int raw = qMin(kSidebarMaxCap, width() - kChromeGutter - minEditorW);
    return qBound(kSidebarMinWidth, raw, kSidebarMaxCap);
}

int MainWindow::clampedSidebarWidth(int width) const
{
    return qBound(kSidebarMinWidth, width, sidebarMaxWidth());
}

void MainWindow::applySidebarWidth(int width, bool remember)
{
    const int shown = clampedSidebarWidth(width);
    if (remember) {
        m_sidebarWidth = shown;
    }
    if (m_sidebar != nullptr) {
        m_sidebar->setFixedWidth(shown);
    }
    applyTitleRowInsets();
}

void MainWindow::clampSidebarToBounds()
{
    if (m_sidebar == nullptr || !m_sidebar->isVisible()) {
        return;
    }
    applySidebarWidth(m_sidebarWidth, false);
}

void MainWindow::updateMinimumWindowWidth()
{
    const bool sidebarOpen = m_sidebar != nullptr && m_sidebar->isVisible();
    const bool previewOpen = m_preview != nullptr && !m_preview->isHidden();
    if (sidebarOpen && previewOpen) {
        setMinimumWidth(648);
    } else {
        setMinimumWidth(640);
    }
}

void MainWindow::syncTitleChrome()
{
    const bool expanded = m_sidebar != nullptr && m_sidebar->isVisible();
    if (m_sidebarOpenButton != nullptr) {
        m_sidebarOpenButton->setVisible(!expanded);
    }
    if (m_menuButton != nullptr) {
        m_menuButton->setVisible(expanded);
    }
    if (m_sidebarCloseButton != nullptr) {
        m_sidebarCloseButton->setVisible(expanded);
    }
    if (m_sidebarHeaderGap != nullptr) {
        m_sidebarHeaderGap->setVisible(expanded);
    }
    applyTitleRowInsets();
}

void MainWindow::setPreviewVisible(bool visible)
{
    if (m_preview == nullptr || m_splitter == nullptr) {
        return;
    }
    if (m_previewTimer != nullptr && !visible) {
        m_previewTimer->stop();
    }
    m_preview->setVisible(visible);
    if (visible) {
        m_editorStack->setMinimumWidth(200);
        m_preview->setMinimumWidth(200);
        const int total = qMax(400, m_splitter->width());
        const int left = total / 2;
        m_splitter->setSizes({left, total - left});
        renderPreview();
    } else {
        m_editorStack->setMinimumWidth(0);
        m_preview->setMinimumWidth(0);
        const int total = qMax(0, m_splitter->width());
        m_splitter->setSizes({total, 0});
    }
    clampSidebarToBounds();
    updateMinimumWindowWidth();
}

void MainWindow::renderPreview()
{
    if (m_preview == nullptr || m_preview->isHidden()) {
        return;
    }
    if (currentTabIsFast()) {
        m_previewBody.clear();
        applyPreviewDocument();
        return;
    }
    QPlainTextEdit *editor = currentEditor();
    const QString text = editor != nullptr ? editor->toPlainText() : QString();
    const QByteArray utf8 = text.toUtf8();
    const std::string html = cimplenote::MarkdownEngine::renderHtml(
        std::string_view(utf8.constData(), static_cast<std::size_t>(utf8.size())));
    m_previewBody = QString::fromUtf8(html.data(), static_cast<int>(html.size()));
    applyPreviewDocument();
}

void MainWindow::applyPreviewTheme()
{
    if (m_preview == nullptr) {
        return;
    }
    QTextDocument *doc = m_preview->document();
    if (doc != nullptr) {
        QFont body = QApplication::font();
        body.setPixelSize(14);
        doc->setDefaultFont(body);
    }
    const QString key = previewChromeKey();
    if (m_previewChromeKey == key) {
        return;
    }
    m_previewChromeKey = key;
    const QPalette pal = palette();
    m_preview->setPalette(pal);
    if (doc != nullptr) {
        doc->setDefaultStyleSheet(previewStyleSheet());
    }
}

void MainWindow::applyPreviewSurfaceFill()
{
    if (m_preview == nullptr) {
        return;
    }
    const QPalette pal = palette();
    const QColor bg = Theme::surfaceBg(pal);
    const QColor midlight = pal.color(QPalette::Active, QPalette::Midlight);
    QPalette previewPal = pal;
    previewPal.setColor(QPalette::Base, bg);
    previewPal.setColor(QPalette::Window, bg);
    m_preview->setPalette(previewPal);
    if (m_preview->viewport() != nullptr) {
        m_preview->viewport()->setAutoFillBackground(true);
        m_preview->viewport()->setPalette(previewPal);
    }
    QTextDocument *doc = m_preview->document();
    if (doc == nullptr) {
        return;
    }
    doc->setDocumentMargin(0);
    QTextFrame *root = doc->rootFrame();
    if (root != nullptr) {
        QTextFrameFormat format = root->frameFormat();
        format.setBackground(bg);
        format.setLeftMargin(32.0);
        format.setRightMargin(32.0);
        format.setTopMargin(28.0);
        format.setBottomMargin(28.0);
        root->setFrameFormat(format);
        applyPreviewHairlines(root, midlight);
    }
}

void MainWindow::applyPreviewDocument()
{
    if (m_preview == nullptr) {
        return;
    }
    applyPreviewTheme();
    const QString html = previewBodyHtml();
    if (html != m_previewAppliedHtml) {
        m_previewAppliedHtml = html;
        m_preview->setHtml(html);
    }
    applyPreviewSurfaceFill();
}

QString MainWindow::previewStyleSheet() const
{
    const QPalette pal = palette();
    const QString bg = Theme::surfaceBg(pal).name();
    const QString fg = pal.color(QPalette::Active, QPalette::Text).name();
    const QString code = pal.color(QPalette::Active, QPalette::AlternateBase).name();
    const QString line = pal.color(QPalette::Active, QPalette::Midlight).name();
    const QString link = pal.color(QPalette::Active, QPalette::Link).name();
    QString family = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    family.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    family.replace(QLatin1Char('\''), QLatin1String("\\'"));
    QString css;
    css += QStringLiteral("body{background-color:");
    css += bg;
    css += QStringLiteral(";color:");
    css += fg;
    css += QStringLiteral(";margin:0;font-family:sans-serif;font-size:14px;line-height:155%;}");
    css += QStringLiteral("code,pre{background-color:");
    css += code;
    css += QStringLiteral(";font-family:'");
    css += family;
    css += QStringLiteral("';font-size:13px;}");
    css += QStringLiteral("h1{font-size:22px;}");
    css += QStringLiteral("h2{font-size:18px;}");
    css += QStringLiteral("h3{font-size:16px;}");
    css += QStringLiteral("h4,h5,h6{font-size:14px;font-weight:600;}");
    css += QStringLiteral(
        "blockquote{margin-left:16px;margin-top:0;margin-right:0;margin-bottom:0;"
        "padding-left:12px;border-width:0 0 0 3px;border-style:solid;border-color:");
    css += line;
    css += QStringLiteral(";}");
    css += QStringLiteral("table,th,td{border-width:1px;border-style:solid;border-color:");
    css += line;
    css += QStringLiteral(";border-collapse:collapse;}");
    css += QStringLiteral("hr{background-color:");
    css += line;
    css += QStringLiteral(";color:");
    css += line;
    css += QStringLiteral(";height:1px;border-width:0;}");
    css += QStringLiteral("a{color:");
    css += link;
    css += QStringLiteral(";}");
    css += QStringLiteral(".preview-unavailable{text-align:center;margin-top:40%;}");
    return css;
}

QString MainWindow::previewChromeKey() const
{
    const QPalette pal = palette();
    return Theme::surfaceBg(pal).name(QColor::HexRgb)
        + pal.color(QPalette::Active, QPalette::Text).name(QColor::HexRgb)
        + pal.color(QPalette::Active, QPalette::AlternateBase).name(QColor::HexRgb)
        + pal.color(QPalette::Active, QPalette::Midlight).name(QColor::HexRgb)
        + pal.color(QPalette::Active, QPalette::Link).name(QColor::HexRgb);
}

QString MainWindow::previewBodyHtml() const
{
    if (currentTabIsFast()) {
        return QStringLiteral(
            "<p class=\"preview-unavailable\">Preview unavailable for large files</p>");
    }
    QString html = m_previewBody;
    html.replace(QLatin1String("<blockquote>"), QLatin1String("<table><tr><td>"));
    html.replace(QLatin1String("</blockquote>"), QLatin1String("</td></tr></table>"));
    return html;
}

void MainWindow::syncSidebar()
{
    if (m_sidebarList == nullptr || m_tabBar == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_sidebarList);
    m_sidebarList->clear();
    for (int index = 0; index < m_tabBar->count(); ++index) {
        auto *item = new QListWidgetItem(m_tabBar->tabText(index));
        const bool dirty = index < m_tabs.size() && m_tabs[index].editor != nullptr
            && m_tabs[index].editor->document()->isModified();
        const QString path = index < m_tabs.size() && m_tabs[index].document != nullptr
            ? m_tabs[index].document->path()
            : QString();
        const QString iconName = sidebarFileIconName(path);
        item->setData(Qt::UserRole, dirty);
        item->setData(kSidebarIconRole, iconName);
        item->setIcon(sidebarFileIcon(iconName));
        m_sidebarList->addItem(item);
    }
    const int current = m_tabBar->currentIndex();
    if (current >= 0 && current < m_sidebarList->count()) {
        m_sidebarList->setCurrentRow(current);
    }
}

void MainWindow::applyIcons()
{
    Icons::refresh();
    if (m_sidebarOpenButton != nullptr) {
        m_sidebarOpenButton->setIcon(Icons::panelLeft());
        m_sidebarOpenButton->setIconSize(QSize(16, 16));
    }
    if (m_menuButton != nullptr) {
        m_menuButton->setIcon(Icons::menu());
        m_menuButton->setIconSize(QSize(16, 16));
    }
    if (m_sidebarCloseButton != nullptr) {
        m_sidebarCloseButton->setIcon(Icons::panelLeftClose());
        m_sidebarCloseButton->setIconSize(QSize(16, 16));
    }
    if (m_newTabButton != nullptr) {
        m_newTabButton->setIcon(Icons::plus());
        m_newTabButton->setIconSize(QSize(16, 16));
    }
    for (const TabSession &tab : m_tabs) {
        if (tab.button != nullptr) {
            tab.button->update();
        }
    }
}

void MainWindow::applyTitleRowInsets()
{
    if (m_titleRow == nullptr) {
        return;
    }
    auto *row = qobject_cast<QHBoxLayout *>(m_titleRow->layout());
    if (row == nullptr) {
        return;
    }
#ifdef Q_OS_MACOS
    const int left = isFullScreen() ? 8 : 78;
    row->setContentsMargins(left, 0, 0, 0);
#elif defined(Q_OS_WIN)
    const int left = 8;
    row->setContentsMargins(left, 0, 146, 0);
#else
    const int left = 8;
    row->setContentsMargins(left, 0, 8, 0);
#endif
    if (m_sidebarHeaderGap != nullptr) {
        const int w = m_sidebar != nullptr ? m_sidebar->width() : kSidebarDefaultWidth;
        m_sidebarHeaderGap->setFixedWidth(qMax(0, 8 + w - 24 - left - 24));
    }
    row->activate();
}

void MainWindow::updateResizeFrame()
{
    auto *frame = static_cast<ResizeFrame *>(m_resizeFrame);
    if (frame == nullptr) {
        return;
    }
    const bool off = isMaximized() || isFullScreen() || m_linuxDesktop == LinuxDesktop::Tiler;
    frame->setVisible(!off);
    if (!off) {
        frame->layoutOver(this);
    }
}

MainWindow::LinuxDesktop MainWindow::detectLinuxDesktop() const
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    const QString session = qEnvironmentVariable("XDG_SESSION_DESKTOP").toLower();
    const QString combined = desktop + QLatin1Char(':') + session;
    const QStringList tilers = {
        QStringLiteral("hyprland"),
        QStringLiteral("sway"),
        QStringLiteral("i3"),
        QStringLiteral("awesome"),
        QStringLiteral("dwm"),
        QStringLiteral("bspwm"),
        QStringLiteral("qtile"),
        QStringLiteral("river"),
        QStringLiteral("niri"),
        QStringLiteral("xmonad"),
        QStringLiteral("herbstluftwm"),
        QStringLiteral("leftwm"),
    };
    for (const QString &tiler : tilers) {
        if (combined.contains(tiler)) {
            return LinuxDesktop::Tiler;
        }
    }
    if (combined.contains(QLatin1String("gnome"))) {
        return LinuxDesktop::Gnome;
    }
    return LinuxDesktop::Kde;
}

QPlainTextEdit *MainWindow::createEditor()
{
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("editorPage"));
    page->setAutoFillBackground(false);
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(32, 28, 32, 28);
    pageLayout->setSpacing(0);
    auto *editor = new QPlainTextEdit(page);
    editor->setObjectName(QStringLiteral("editor"));
    editor->setFrameStyle(QFrame::NoFrame);
    editor->setAutoFillBackground(false);
    editor->viewport()->setAutoFillBackground(false);
    editor->viewport()->setAttribute(Qt::WA_NoSystemBackground, true);
    editor->setPlaceholderText(QString());
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(14);
    editor->setFont(font);
    editor->document()->setDocumentMargin(0);
    editor->setUndoRedoEnabled(true);
    editor->document()->setModified(false);
    pageLayout->addWidget(editor);
    connect(editor, &QPlainTextEdit::textChanged, this, [this]() { onEditorTextChanged(); });
    connect(editor->document(), &QTextDocument::modificationChanged, this, [this](bool) { onModificationChanged(); });
    return editor;
}

void MainWindow::newTab()
{
    TabSession session;
    session.editor = createEditor();
    session.document = new Document(this);
    session.highlighter = new MarkdownHighlighter(session.editor->document());
    session.highlighter->applyPalette(palette());
    const int index = m_tabBar->addTab(untitledTitle());
    m_editorStack->insertWidget(index, session.editor->parentWidget());
    m_tabs.insert(index, session);
    attachTabButton(index);
    applyEditorPolicy(index);
    m_tabBar->setCurrentIndex(index);
    session.editor->document()->setModified(false);
    session.editor->setFocus();
    updateTabTitle(index);
    updateWindowTitle();
    updateSaveEnabled();
    syncEditorName();
    syncSidebar();
}

void MainWindow::attachTabButton(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    auto *button = new TabButton(m_tabBar);
    button->setDocument(m_tabs[index].editor->document());
    m_tabBar->setTabButton(index, QTabBar::RightSide, button);
    m_tabs[index].button = button;
    connect(button, &QAbstractButton::clicked, this, [this, button]() {
        for (int i = 0; i < m_tabBar->count(); ++i) {
            if (m_tabBar->tabButton(i, QTabBar::RightSide) == button) {
                closeTabAt(i, true);
                return;
            }
        }
    });
}

void MainWindow::openFile()
{
    const QString path = chooseFile(false);
    if (path.isEmpty()) {
        return;
    }
    const int existing = indexOfPath(path);
    if (existing >= 0) {
        m_tabBar->setCurrentIndex(existing);
        return;
    }
    if (!tabIsEmptyUntitled(currentIndex())) {
        newTab();
    }
    QString error;
    if (!loadFromPath(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
        if (tabIsEmptyUntitled(currentIndex()) && m_tabs.size() > 1) {
            closeTabAt(currentIndex(), false);
        }
    }
}

void MainWindow::saveFile()
{
    Document *document = currentDocument();
    if (document == nullptr) {
        return;
    }
    if (document->path().isEmpty()) {
        saveFileAs();
        return;
    }
    QString error;
    if (!saveToPath(document->path(), &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
    }
}

void MainWindow::saveFileAs()
{
    const QString path = chooseFile(true);
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!saveToPath(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
    }
}

QString MainWindow::chooseFile(bool save)
{
    QFileDialog dialog(this, save ? QStringLiteral("Save As") : QStringLiteral("Open"));
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    dialog.setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    dialog.setFileMode(save ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    if (dialog.exec() != QDialog::Accepted) {
        return {};
    }
    const QStringList files = dialog.selectedFiles();
    if (files.isEmpty()) {
        return {};
    }
    return files.constFirst();
}

bool MainWindow::loadFromPath(const QString &path, QString *error)
{
    const int existing = indexOfPath(path);
    if (existing >= 0) {
        m_tabBar->setCurrentIndex(existing);
        return true;
    }
    if (m_tabs.isEmpty()) {
        newTab();
    }
    FileLoader::Load loaded;
    QString localError;
    QString *outError = error != nullptr ? error : &localError;
    if (!FileLoader::load(path, &loaded, outError)) {
        return false;
    }
    const int index = currentIndex();
    TabSession &session = m_tabs[index];
    session.document->setUtf8(loaded.utf8, loaded.lineEnding);
    session.document->setPath(path);
    session.utf8ByteCache = -1;
    session.utf8Revision = -1;
    {
        const QSignalBlocker editorBlocker(session.editor);
        const QSignalBlocker documentBlocker(session.editor->document());
        session.editor->setPlainText(session.document->text());
        applyEditorPolicy(index);
        session.editor->document()->setModified(false);
        session.document->setDirty(false);
    }
    updateTabTitle(index);
    updateWindowTitle();
    if (m_saveAction != nullptr) {
        m_saveAction->setEnabled(false);
    }
    if (session.button != nullptr) {
        session.button->update();
    }
    return true;
}

bool MainWindow::saveToPath(const QString &path, QString *error)
{
    const int index = currentIndex();
    if (index < 0) {
        return false;
    }
    QString localError;
    QString *outError = error != nullptr ? error : &localError;
    const QByteArray bytes = editorBytes(index);
    if (!SafeWrite::write(path, bytes, outError)) {
        return false;
    }
    TabSession &session = m_tabs[index];
    FileLoader::LineEnding ending = session.document->lineEnding();
    FileLoader::analyze(bytes, &ending, nullptr);
    session.document->setUtf8(bytes, ending);
    session.document->setPath(path);
    session.document->setDirty(false);
    session.editor->document()->setModified(false);
    applyEditorPolicy(index);
    updateTabTitle(index);
    updateWindowTitle();
    updateSaveEnabled();
    return true;
}

QString MainWindow::sizeModeNotice() const
{
    Document *document = currentDocument();
    return document != nullptr ? document->sizeModeNotice() : QString();
}

int MainWindow::undoLimit() const
{
    Document *document = currentDocument();
    return document != nullptr ? document->undoLimit() : -1;
}

bool MainWindow::highlightingEnabled() const
{
    const int index = currentIndex();
    if (index < 0) {
        return false;
    }
    return !tabIsFast(index);
}

QString MainWindow::documentPath() const
{
    Document *document = currentDocument();
    return document != nullptr ? document->path() : QString();
}

void MainWindow::applyEditorPolicy(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    QTextDocument *doc = m_tabs[index].editor->document();
    doc->setMaximumBlockCount(0);
    syncFastMode(index);
    if (index == currentIndex() && m_preview != nullptr && !m_preview->isHidden()) {
        if (m_previewTimer != nullptr) {
            m_previewTimer->stop();
        }
        renderPreview();
    }
}

QByteArray MainWindow::editorBytes(int index) const
{
    const TabSession &session = m_tabs.at(index);
    return FileLoader::encode(
        session.editor->toPlainText(), session.document->lineEnding(), session.document->utf8());
}

void MainWindow::closeCurrentTab()
{
    closeTabAt(currentIndex(), true);
}

void MainWindow::closeTabAt(int index, bool promptIfModified)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    if (promptIfModified && m_tabs[index].editor->document()->isModified()) {
        if (!promptToSaveTab(index)) {
            return;
        }
        if (index >= m_tabs.size()) {
            return;
        }
    }
    TabSession session = m_tabs.takeAt(index);
    QWidget *page = session.editor != nullptr ? session.editor->parentWidget() : nullptr;
    {
        const QSignalBlocker barBlocker(m_tabBar);
        if (page != nullptr) {
            m_editorStack->removeWidget(page);
        }
        m_tabBar->removeTab(index);
    }
    session.editor->deleteLater();
    if (page != nullptr) {
        page->deleteLater();
    }
    session.document->deleteLater();
    if (m_tabs.isEmpty()) {
        newTab();
        return;
    }
    onCurrentTabChanged(m_tabBar->currentIndex());
}

bool MainWindow::promptToSaveTab(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return true;
    }
    const QString title = noteTitle(index);
    const auto result = QMessageBox::question(
        this,
        QStringLiteral("CimpleNote"),
        QStringLiteral("Save changes to \"%1\"?").arg(title),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (result == QMessageBox::Cancel) {
        return false;
    }
    if (result == QMessageBox::Discard) {
        return true;
    }
    const int previous = currentIndex();
    m_tabBar->setCurrentIndex(index);
    saveFile();
    m_tabBar->setCurrentIndex(previous);
    return !m_tabs[index].editor->document()->isModified();
}

void MainWindow::nextTab()
{
    const int count = m_tabBar->count();
    if (count <= 0) {
        return;
    }
    m_tabBar->setCurrentIndex((m_tabBar->currentIndex() + 1) % count);
}

void MainWindow::previousTab()
{
    const int count = m_tabBar->count();
    if (count <= 0) {
        return;
    }
    m_tabBar->setCurrentIndex((m_tabBar->currentIndex() + count - 1) % count);
}

void MainWindow::onTabMoved(int from, int to)
{
    if (from < 0 || to < 0 || from >= m_tabs.size() || to >= m_tabs.size()) {
        return;
    }
    m_tabs.move(from, to);
    QWidget *widget = m_editorStack->widget(from);
    m_editorStack->removeWidget(widget);
    m_editorStack->insertWidget(to, widget);
    syncEditorName();
    syncSidebar();
}

void MainWindow::onCurrentTabChanged(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    m_editorStack->setCurrentIndex(index);
    m_tabs[index].editor->setFocus();
    updateWindowTitle();
    updateSaveEnabled();
    syncEditorName();
    syncSidebar();
    for (const TabSession &tab : m_tabs) {
        if (tab.button != nullptr) {
            tab.button->update();
        }
    }
    if (m_previewTimer != nullptr) {
        m_previewTimer->stop();
    }
    if (m_preview != nullptr && !m_preview->isHidden()) {
        renderPreview();
    }
}

void MainWindow::onEditorTextChanged()
{
    const int index = indexOfEditor(qobject_cast<QPlainTextEdit *>(sender()));
    if (index < 0) {
        return;
    }
    TabSession &session = m_tabs[index];
    const bool wasFast = tabIsFast(index);
    if (session.document != nullptr && session.editor != nullptr
        && session.editor->document() != nullptr) {
        session.document->setDirty(session.editor->document()->isModified());
    }
    updateTabTitle(index);
    syncFastMode(index);
    if (index == currentIndex()) {
        updateWindowTitle();
        if (m_preview != nullptr && !m_preview->isHidden()) {
            const bool fast = tabIsFast(index);
            if (fast || wasFast) {
                if (m_previewTimer != nullptr) {
                    m_previewTimer->stop();
                }
                renderPreview();
            } else if (m_previewTimer != nullptr) {
                m_previewTimer->start();
            }
        }
    }
}

void MainWindow::onModificationChanged()
{
    updateSaveEnabled();
    for (const TabSession &tab : m_tabs) {
        if (tab.button != nullptr) {
            tab.button->update();
        }
    }
    syncSidebar();
}

void MainWindow::updateTabTitle(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    m_tabBar->setTabText(index, noteTitle(index));
    syncSidebar();
}

void MainWindow::updateWindowTitle()
{
    setWindowTitle(windowTitleFor(noteTitle(currentIndex())));
}

void MainWindow::updateSaveEnabled()
{
    QPlainTextEdit *editor = currentEditor();
    const bool modified = editor != nullptr && editor->document()->isModified();
    if (m_saveAction != nullptr) {
        m_saveAction->setEnabled(modified);
    }
    Document *document = currentDocument();
    if (document != nullptr) {
        document->setDirty(modified);
    }
}

void MainWindow::syncEditorName()
{
    for (int index = 0; index < m_tabs.size(); ++index) {
        m_tabs[index].editor->setObjectName(QStringLiteral("editor"));
    }
}

QPlainTextEdit *MainWindow::currentEditor() const
{
    const int index = currentIndex();
    if (index < 0 || index >= m_tabs.size()) {
        return nullptr;
    }
    return m_tabs[index].editor;
}

Document *MainWindow::currentDocument() const
{
    const int index = currentIndex();
    if (index < 0 || index >= m_tabs.size()) {
        return nullptr;
    }
    return m_tabs[index].document;
}

int MainWindow::currentIndex() const
{
    return m_tabBar != nullptr ? m_tabBar->currentIndex() : -1;
}

int MainWindow::indexOfPath(const QString &path) const
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    const QString absolute = QFileInfo(path).absoluteFilePath();
    for (int index = 0; index < m_tabs.size(); ++index) {
        const QString tabPath = m_tabs[index].document->path();
        if (tabPath.isEmpty()) {
            continue;
        }
        const QFileInfo info(tabPath);
        if (info.canonicalFilePath() == canonical && !canonical.isEmpty()) {
            return index;
        }
        if (info.absoluteFilePath() == absolute) {
            return index;
        }
    }
    return -1;
}

int MainWindow::indexOfEditor(const QPlainTextEdit *editor) const
{
    for (int index = 0; index < m_tabs.size(); ++index) {
        if (m_tabs[index].editor == editor) {
            return index;
        }
    }
    return -1;
}

QString MainWindow::noteTitle(int index) const
{
    if (index < 0 || index >= m_tabs.size()) {
        return untitledTitle();
    }
    return firstNonEmptyLine(m_tabs[index].editor->toPlainText());
}

bool MainWindow::tabIsEmptyUntitled(int index) const
{
    if (index < 0 || index >= m_tabs.size()) {
        return false;
    }
    const TabSession &session = m_tabs[index];
    return session.document->path().isEmpty() && session.editor->toPlainText().isEmpty()
        && !session.editor->document()->isModified();
}

bool MainWindow::tabIsFast(int index) const
{
    if (index < 0 || index >= m_tabs.size()) {
        return false;
    }
    const TabSession &session = m_tabs[index];
    if (session.editor == nullptr || session.editor->document() == nullptr) {
        return session.document != nullptr
            && session.document->sizeMode() == Document::SizeMode::Fast;
    }
    const qint64 chars = static_cast<qint64>(session.editor->document()->characterCount());
    if (chars >= Document::fastThresholdBytes()) {
        return true;
    }
    if (chars * 3 < Document::fastThresholdBytes()) {
        return false;
    }
    if (session.document == nullptr || !session.document->isDirty()) {
        return session.document != nullptr
            && session.document->sizeMode() == Document::SizeMode::Fast;
    }
    return editorUtf8Bytes(index) >= Document::fastThresholdBytes();
}

qint64 MainWindow::editorUtf8Bytes(int index) const
{
    const TabSession &session = m_tabs[index];
    QTextDocument *doc = session.editor->document();
    const int revision = doc->revision();
    if (session.utf8Revision == revision && session.utf8ByteCache >= 0) {
        return session.utf8ByteCache;
    }
    qint64 bytes = 0;
    const int newlineBytes =
        session.document != nullptr
                && session.document->lineEnding() == FileLoader::LineEnding::Crlf
            ? 2
            : 1;
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        bytes += static_cast<qint64>(block.text().toUtf8().size());
        if (block.next().isValid()) {
            bytes += newlineBytes;
        }
    }
    session.utf8ByteCache = bytes;
    session.utf8Revision = revision;
    return bytes;
}

bool MainWindow::currentTabIsFast() const
{
    return tabIsFast(currentIndex());
}

void MainWindow::syncFastMode(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }
    QPlainTextEdit *editor = m_tabs[index].editor;
    Document *document = m_tabs[index].document;
    MarkdownHighlighter *highlighter = m_tabs[index].highlighter;
    if (editor == nullptr || document == nullptr) {
        return;
    }
    QTextDocument *doc = editor->document();
    const bool fast = tabIsFast(index);
    if (highlighter != nullptr) {
        highlighter->setEnabled(!fast);
    }
    if (fast) {
        editor->setUndoRedoEnabled(false);
        doc->setUndoRedoEnabled(false);
        doc->clearUndoRedoStacks();
        editor->setProperty("sizeModeNotice", document->sizeModeNotice());
        editor->setStatusTip(document->sizeModeNotice());
    } else {
        editor->setUndoRedoEnabled(true);
        doc->setUndoRedoEnabled(true);
        editor->setProperty("sizeModeNotice", QString());
        editor->setStatusTip(QString());
    }
}

bool MainWindow::previewAllowsUrl(const QUrl &url) const
{
    if (!url.isValid() || url.isRelative() || url.host().isEmpty()) {
        return false;
    }
    const QString scheme = url.scheme();
    return scheme == QLatin1String("http") || scheme == QLatin1String("https");
}

void MainWindow::openPreviewAnchor(const QUrl &url)
{
    if (!previewAllowsUrl(url)) {
        return;
    }
    QDesktopServices::openUrl(url);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    for (int index = 0; index < m_tabs.size(); ++index) {
        if (!m_tabs[index].editor->document()->isModified()) {
            continue;
        }
        if (!promptToSaveTab(index)) {
            event->ignore();
            return;
        }
    }
    event->accept();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        applyTitleRowInsets();
        updateResizeFrame();
    }
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        applyIcons();
        syncSidebar();
        const QPalette pal = palette();
        for (const TabSession &tab : m_tabs) {
            if (tab.highlighter != nullptr) {
                tab.highlighter->applyPalette(pal);
            }
        }
        if (m_preview != nullptr && !m_preview->isHidden()) {
            const QString previousChrome = m_previewChromeKey;
            applyPreviewTheme();
            if (m_previewChromeKey != previousChrome) {
                QTimer::singleShot(0, this, [this]() {
                    if (m_preview == nullptr || m_preview->isHidden()) {
                        return;
                    }
                    m_previewAppliedHtml.clear();
                    applyPreviewDocument();
                });
            }
        }
    }
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    clampSidebarToBounds();
    updateResizeFrame();
}
