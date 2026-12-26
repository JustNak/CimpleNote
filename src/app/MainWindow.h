#ifndef CIMPLENOTE_MAINWINDOW_H
#define CIMPLENOTE_MAINWINDOW_H

#include <QMainWindow>
#include <QString>

class Document;
class QPlainTextEdit;

class MainWindow : public QMainWindow
{
public:
    explicit MainWindow(QWidget *parent = nullptr);

    bool loadFromPath(const QString &path, QString *error = nullptr);
    bool saveToPath(const QString &path, QString *error = nullptr);
    QString sizeModeNotice() const;
    int undoLimit() const;
    bool highlightingEnabled() const;
    QString documentPath() const;

private:
    void openFile();
    void saveFile();
    void saveFileAs();
    void applyEditorPolicy();
    QByteArray editorBytes() const;

    QPlainTextEdit *m_editor;
    Document *m_document;
};

#endif
