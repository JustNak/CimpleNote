#include "Theme.h"

#include <QApplication>
#include <QColor>
#include <QFile>
#include <QLatin1String>
#include <QObject>
#include <QPalette>
#include <QString>
#include <QStyle>
#include <QWidget>

namespace {

QColor colorFromHex(const char *hex)
{
    return QColor(QLatin1String(hex));
}

void setActiveAndInactive(QPalette &palette, QPalette::ColorRole role, const QColor &color)
{
    palette.setColor(QPalette::Active, role, color);
    palette.setColor(QPalette::Inactive, role, color);
}

struct RoleHex {
    QPalette::ColorRole role;
    const char *light;
    const char *dark;
};

const RoleHex kRoles[] = {
    {QPalette::Window, "#D8DCE2", "#22272E"},
    {QPalette::Button, "#D8DCE2", "#22272E"},
    {QPalette::Base, "#F3F5F7", "#171B20"},
    {QPalette::AlternateBase, "#E4E7EB", "#1C2127"},
    {QPalette::Text, "#1A1F26", "#E6E8EB"},
    {QPalette::WindowText, "#1A1F26", "#E6E8EB"},
    {QPalette::ButtonText, "#1A1F26", "#E6E8EB"},
    {QPalette::Highlight, "#3E5C8A", "#6B8FC4"},
    {QPalette::HighlightedText, "#F3F5F7", "#171B20"},
    {QPalette::Mid, "#B0B6BE", "#3E4650"},
    {QPalette::Midlight, "#C4C9D0", "#323940"},
    {QPalette::Dark, "#7A828C", "#0F1215"},
    {QPalette::Light, "#EEF0F3", "#2C333B"},
    {QPalette::ToolTipBase, "#1A1F26", "#E6E8EB"},
    {QPalette::ToolTipText, "#F3F5F7", "#171B20"},
};

QPalette makePalette(bool dark)
{
    QPalette palette;
    for (const RoleHex &entry : kRoles) {
        const QColor color = colorFromHex(dark ? entry.dark : entry.light);
        setActiveAndInactive(palette, entry.role, color);
    }

    const QColor disabledText = colorFromHex(dark ? "#8A929C" : "#7A828C");
    setActiveAndInactive(palette, QPalette::PlaceholderText, disabledText);

    const QColor darkColor = palette.color(QPalette::Active, QPalette::Dark);
    const QColor highlightColor = palette.color(QPalette::Active, QPalette::Highlight);
    const QColor highlightedTextColor = palette.color(QPalette::Active, QPalette::HighlightedText);
    setActiveAndInactive(palette, QPalette::Shadow, darkColor);
    setActiveAndInactive(palette, QPalette::Accent, highlightColor);
    setActiveAndInactive(palette, QPalette::Link, highlightColor);
    setActiveAndInactive(palette, QPalette::LinkVisited, highlightColor);
    setActiveAndInactive(palette, QPalette::BrightText, highlightedTextColor);

    for (int index = 0; index < QPalette::NColorRoles; ++index) {
        const auto role = static_cast<QPalette::ColorRole>(index);
        if (role == QPalette::NoRole) {
            continue;
        }
        const QColor active = palette.color(QPalette::Active, role);
        palette.setColor(QPalette::Inactive, role, active);
        if (role == QPalette::Text || role == QPalette::WindowText || role == QPalette::ButtonText) {
            palette.setColor(QPalette::Disabled, role, disabledText);
        } else {
            palette.setColor(QPalette::Disabled, role, active);
        }
    }
    return palette;
}

void repolishWidgetTree(QWidget *widget)
{
    if (widget == nullptr) {
        return;
    }
    QStyle *style = widget->style();
    if (style != nullptr) {
        style->unpolish(widget);
        style->polish(widget);
    }
    widget->update();
    const QObjectList children = widget->children();
    for (QObject *child : children) {
        if (auto *childWidget = qobject_cast<QWidget *>(child)) {
            repolishWidgetTree(childWidget);
        }
    }
}

} // namespace

QPalette Theme::paletteFor(Qt::ColorScheme scheme)
{
    if (scheme == Qt::ColorScheme::Dark) {
        return makePalette(true);
    }
    return makePalette(false);
}

QColor Theme::frameBg(const QPalette &palette)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor base = palette.color(QPalette::Base);
    return window.lightness() <= base.lightness() ? window : base;
}

QColor Theme::sidebarRowBg(const QPalette &palette)
{
    return palette.color(QPalette::AlternateBase);
}

QColor Theme::surfaceBg(const QPalette &palette)
{
    const QColor window = palette.color(QPalette::Window);
    const QColor base = palette.color(QPalette::Base);
    return window.lightness() >= base.lightness() ? window : base;
}

QColor Theme::surfaceBorder(const QPalette &palette)
{
    return palette.color(QPalette::Midlight);
}

QColor Theme::mutedIconStroke(const QPalette &palette)
{
    const QColor ink = palette.color(QPalette::Active, QPalette::ButtonText);
    const QColor mute = palette.color(QPalette::Active, QPalette::PlaceholderText);
    return QColor((ink.red() + 3 * mute.red() + 2) / 4,
                  (ink.green() + 3 * mute.green() + 2) / 4,
                  (ink.blue() + 3 * mute.blue() + 2) / 4);
}

void Theme::apply(Qt::ColorScheme scheme)
{
    QApplication *app = qApp;
    if (app == nullptr) {
        return;
    }
    const QPalette palette = paletteFor(scheme);
    app->setPalette(palette);

    static QString cachedStyle;
    if (cachedStyle.isEmpty()) {
        QFile style(QStringLiteral(":/style/app.qss"));
        if (style.open(QIODevice::ReadOnly)) {
            cachedStyle = QString::fromUtf8(style.readAll());
        }
    }
    if (cachedStyle.isEmpty()) {
        return;
    }
    if (app->styleSheet().isEmpty()) {
        app->setStyleSheet(cachedStyle);
        return;
    }
    // setStyleSheet() on an already-installed sheet calls
    // QStyleSheetStyle::repolish(qApp), which drops every rule cache and
    // re-parses app.qss. That updates palette() refs but exceeds the 16 ms
    // Linux sanitizer budget. Unpolish/polish the live tree instead.
    const QWidgetList tops = app->topLevelWidgets();
    for (QWidget *top : tops) {
        repolishWidgetTree(top);
    }
}
