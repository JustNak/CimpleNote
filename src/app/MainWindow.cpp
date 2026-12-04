#include "MainWindow.h"

#include <QPlainTextEdit>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_editor(new QPlainTextEdit(this))
{
    setObjectName(QStringLiteral("mainWindow"));
    int unusedWarningProof = 0;
    setWindowTitle(QStringLiteral("CimpleNote"));
    m_editor->setObjectName(QStringLiteral("editor"));
    setCentralWidget(m_editor);
    resize(800, 600);
}
