#include "Icons.h"

#include <QApplication>
#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>
#include <QWidget>
#include <QtGlobal>

namespace {

QHash<QString, QPixmap> g_pixmaps;

QString cacheKey(const QString &path, int logicalSize, const QColor &color, qreal dpr)
{
    return path + QLatin1Char('|') + QString::number(logicalSize) + QLatin1Char('|')
        + color.name(QColor::HexRgb) + QLatin1Char('|')
        + QString::number(qRound(dpr * 100));
}

qreal devicePixelRatio()
{
    if (QApplication *app = qApp) {
        const QWidgetList widgets = app->allWidgets();
        for (QWidget *widget : widgets) {
            if (widget != nullptr && widget->windowHandle() != nullptr) {
                return widget->devicePixelRatioF();
            }
        }
        return app->devicePixelRatio();
    }
    return 1.0;
}

QByteArray svgWithColor(const QString &resourcePath, const QColor &color, int logicalSize)
{
    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QByteArray data = file.readAll();
    data.replace("currentColor", color.name(QColor::HexRgb).toLatin1());
    // Lucide ships stroke-width 2 in a 24 viewBox. Tab close is 12px with
    // stroke 2, so the viewBox stroke must be doubled when rendering at 12.
    if (logicalSize == 12) {
        data.replace("stroke-width=\"2\"", "stroke-width=\"4\"");
    }
    return data;
}

} // namespace

QPixmap Icons::stroke(const QString &resourcePath, int logicalSize, const QColor &color)
{
    const qreal dpr = devicePixelRatio();
    const QString key = cacheKey(resourcePath, logicalSize, color, dpr);
    const auto found = g_pixmaps.constFind(key);
    if (found != g_pixmaps.cend()) {
        return found.value();
    }

    const QByteArray svg = svgWithColor(resourcePath, color, logicalSize);
    const int pixelSize = qMax(1, qRound(static_cast<qreal>(logicalSize) * dpr));
    QImage image(pixelSize, pixelSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (!svg.isEmpty()) {
        QSvgRenderer renderer(svg);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(0, 0, pixelSize, pixelSize));
    }
    QPixmap pixmap = QPixmap::fromImage(image);
    pixmap.setDevicePixelRatio(dpr);
    g_pixmaps.insert(key, pixmap);
    return pixmap;
}

QIcon Icons::menu()
{
    const QPalette palette = QApplication::palette();
    QIcon icon;
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/menu.svg"), 16, palette.color(QPalette::Active, QPalette::ButtonText)),
        QIcon::Normal);
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/menu.svg"), 16, palette.color(QPalette::Disabled, QPalette::ButtonText)),
        QIcon::Disabled);
    return icon;
}

QIcon Icons::plus()
{
    const QPalette palette = QApplication::palette();
    QIcon icon;
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/plus.svg"), 16, palette.color(QPalette::Active, QPalette::ButtonText)),
        QIcon::Normal);
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/plus.svg"), 16, palette.color(QPalette::Disabled, QPalette::ButtonText)),
        QIcon::Disabled);
    return icon;
}

QIcon Icons::panelLeft()
{
    const QPalette palette = QApplication::palette();
    QIcon icon;
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/panel-left.svg"), 16,
               palette.color(QPalette::Active, QPalette::ButtonText)),
        QIcon::Normal);
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/panel-left.svg"), 16,
               palette.color(QPalette::Disabled, QPalette::ButtonText)),
        QIcon::Disabled);
    return icon;
}

QIcon Icons::panelLeftClose()
{
    const QPalette palette = QApplication::palette();
    QIcon icon;
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/panel-left-close.svg"), 16,
               palette.color(QPalette::Active, QPalette::ButtonText)),
        QIcon::Normal);
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/panel-left-close.svg"), 16,
               palette.color(QPalette::Disabled, QPalette::ButtonText)),
        QIcon::Disabled);
    return icon;
}

QIcon Icons::fileCode()
{
    const QPalette palette = QApplication::palette();
    QIcon icon;
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/file-code.svg"), 14,
               palette.color(QPalette::Active, QPalette::ButtonText)),
        QIcon::Normal);
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/file-code.svg"), 14,
               palette.color(QPalette::Disabled, QPalette::ButtonText)),
        QIcon::Disabled);
    return icon;
}

QIcon Icons::fileText()
{
    const QPalette palette = QApplication::palette();
    QIcon icon;
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/file-text.svg"), 14,
               palette.color(QPalette::Active, QPalette::ButtonText)),
        QIcon::Normal);
    icon.addPixmap(
        stroke(QStringLiteral(":/icons/file-text.svg"), 14,
               palette.color(QPalette::Disabled, QPalette::ButtonText)),
        QIcon::Disabled);
    return icon;
}

void Icons::refresh()
{
    g_pixmaps.clear();
}
