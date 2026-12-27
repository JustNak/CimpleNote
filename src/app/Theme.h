#ifndef CIMPLENOTE_THEME_H
#define CIMPLENOTE_THEME_H

#include <QPalette>

class Theme
{
public:
    static QPalette paletteFor(Qt::ColorScheme scheme);
    static void apply(Qt::ColorScheme scheme);

    static QColor frameBg(const QPalette &palette);
    static QColor sidebarRowBg(const QPalette &palette);
    static QColor surfaceBg(const QPalette &palette);
    static QColor surfaceBorder(const QPalette &palette);
    static QColor mutedIconStroke(const QPalette &palette);
};

#endif
