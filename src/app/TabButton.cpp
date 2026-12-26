#include "TabButton.h"

#include "Icons.h"

#include <QColor>
#include <QCursor>
#include <QEnterEvent>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabBar>
#include <QTextDocument>
#include <QToolTip>

TabButton::TabButton(QTabBar *tabBar)
    : QAbstractButton(tabBar)
    , m_tabBar(tabBar)
{
    setObjectName(QStringLiteral("tabButton"));
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
    setToolTip(QStringLiteral("Close"));
    setFixedSize(16, 16);
    setAttribute(Qt::WA_Hover, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAutoFillBackground(false);
    if (m_tabBar != nullptr) {
        m_tabBar->setMouseTracking(true);
        m_tabBar->installEventFilter(this);
    }
}

void TabButton::setDocument(QTextDocument *document)
{
    if (m_document != nullptr) {
        disconnect(m_document, nullptr, this, nullptr);
    }
    m_document = document;
    if (m_document != nullptr) {
        connect(m_document, &QTextDocument::modificationChanged, this, [this](bool) { update(); });
    }
    update();
}

QSize TabButton::sizeHint() const
{
    return QSize(16, 16);
}

QSize TabButton::minimumSizeHint() const
{
    return QSize(16, 16);
}

int TabButton::tabIndex() const
{
    if (m_tabBar == nullptr) {
        return -1;
    }
    for (int index = 0; index < m_tabBar->count(); ++index) {
        if (m_tabBar->tabButton(index, QTabBar::RightSide) == this) {
            return index;
        }
    }
    return -1;
}

bool TabButton::tabHovered() const
{
    if (m_tabBar == nullptr) {
        return false;
    }
    const int index = tabIndex();
    if (index < 0) {
        return false;
    }
    const QPoint pos = m_tabBar->mapFromGlobal(QCursor::pos());
    return m_tabBar->tabRect(index).contains(pos);
}

bool TabButton::isActive() const
{
    if (m_tabBar == nullptr) {
        return false;
    }
    return m_tabBar->currentIndex() == tabIndex();
}

bool TabButton::isModified() const
{
    return m_document != nullptr && m_document->isModified();
}

QString TabButton::markerState() const
{
    const bool hovered = underMouse() || tabHovered();
    const bool active = isActive();
    const bool modified = isModified();
    if (hovered) {
        return QStringLiteral("x-on-mid");
    }
    if (!active && !modified) {
        return QStringLiteral("hidden");
    }
    if (modified) {
        return QStringLiteral("disc");
    }
    return QStringLiteral("x");
}

void TabButton::paintEvent(QPaintEvent *)
{
    const bool hovered = underMouse() || tabHovered();
    const bool active = isActive();
    const bool modified = isModified();
    if (!hovered && !active && !modified) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF bounds = QRectF(rect());

    if (hovered) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(palette().color(QPalette::Light));
        painter.drawRoundedRect(bounds, 6.0, 6.0);
        const QPixmap glyph = Icons::stroke(
            QStringLiteral(":/icons/x.svg"),
            12,
            palette().color(QPalette::Active, QPalette::ButtonText));
        const qreal x = (width() - 12) / 2.0;
        const qreal y = (height() - 12) / 2.0;
        painter.drawPixmap(QRectF(x, y, 12, 12), glyph, QRectF(QPointF(0, 0), QSizeF(glyph.size()) / glyph.devicePixelRatio()));
        return;
    }

    if (modified) {
        painter.setPen(Qt::NoPen);
        QColor disc = palette().color(QPalette::Active, QPalette::Text);
        disc.setAlphaF(static_cast<float>(0.65));
        painter.setBrush(disc);
        painter.drawEllipse(QRectF(5.5, 5.5, 5.0, 5.0));
        return;
    }

    const QPixmap glyph = Icons::stroke(
        QStringLiteral(":/icons/x.svg"),
        12,
        palette().color(QPalette::Active, QPalette::ButtonText));
    const qreal x = (width() - 12) / 2.0;
    const qreal y = (height() - 12) / 2.0;
    painter.drawPixmap(QRectF(x, y, 12, 12), glyph, QRectF(QPointF(0, 0), QSizeF(glyph.size()) / glyph.devicePixelRatio()));
}

void TabButton::enterEvent(QEnterEvent *event)
{
    QAbstractButton::enterEvent(event);
    update();
}

void TabButton::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    update();
}

void TabButton::changeEvent(QEvent *event)
{
    QAbstractButton::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        update();
    }
}

bool TabButton::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_tabBar) {
        switch (event->type()) {
        case QEvent::MouseMove:
        case QEvent::HoverMove:
        case QEvent::Leave:
        case QEvent::HoverLeave:
            update();
            break;
        default:
            break;
        }
    }
    return QAbstractButton::eventFilter(watched, event);
}
