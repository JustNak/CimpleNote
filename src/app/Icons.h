#ifndef CIMPLENOTE_ICONS_H
#define CIMPLENOTE_ICONS_H

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

class Icons
{
public:
    static QIcon menu();
    static QIcon plus();
    static QIcon panelLeft();
    static QIcon panelLeftClose();
    static QIcon fileCode();
    static QIcon fileText();
    static QPixmap stroke(const QString &resourcePath, int logicalSize, const QColor &color);
    static void refresh();

private:
    Icons() = delete;
};

#endif
