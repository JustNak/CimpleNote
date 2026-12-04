#ifndef CIMPLENOTE_MAINWINDOW_H
#define CIMPLENOTE_MAINWINDOW_H

#include <QMainWindow>

class QPlainTextEdit;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    QPlainTextEdit *m_editor;
};

#endif
