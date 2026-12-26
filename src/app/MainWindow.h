#ifndef CIMPLENOTE_MAINWINDOW_H
#define CIMPLENOTE_MAINWINDOW_H

#include <QMainWindow>
#include <QString>

class QPlainTextEdit;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    void openFile();
    void saveFile();
    void saveFileAs();
    bool saveToPath(const QString &path);
    QByteArray encodeEditorBytes() const;

    QPlainTextEdit *m_editor;
    QString m_path;
    bool m_crlf = false;
};

#endif
