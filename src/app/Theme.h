#ifndef CIMPLENOTE_THEME_H
#define CIMPLENOTE_THEME_H

#include <QPalette>

class Theme
{
public:
    static QPalette paletteFor(Qt::ColorScheme scheme);
    static void apply(Qt::ColorScheme scheme);
};

#endif
