#ifndef CIMPLENOTE_TABBUTTON_H
#define CIMPLENOTE_TABBUTTON_H

#include <QAbstractButton>
#include <QPointer>

class QTabBar;
class QTextDocument;

class TabButton : public QAbstractButton
{
public:
    explicit TabButton(QTabBar *tabBar);

    void setDocument(QTextDocument *document);
    QString markerState() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    int tabIndex() const;
    bool tabHovered() const;
    bool isActive() const;
    bool isModified() const;

    QTabBar *m_tabBar;
    QPointer<QTextDocument> m_document;
};

#endif
