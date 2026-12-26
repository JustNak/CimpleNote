#include "MainWindow.h"

#include "../core/Document.h"
#include "../storage/FileLoader.h"
#include "../storage/SafeWrite.h"

#include <QAction>
#include <QFileDialog>
#include <QKeySequence>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QTextDocument>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_editor(new QPlainTextEdit(this))
    , m_document(new Document(this))
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("CimpleNote"));
    m_editor->setObjectName(QStringLiteral("editor"));
    setCentralWidget(m_editor);
    resize(800, 600);

    auto *openAction = new QAction(this);
    openAction->setObjectName(QStringLiteral("actionOpen"));
    openAction->setShortcut(QKeySequence::Open);
    openAction->setShortcutContext(Qt::WindowShortcut);
    addAction(openAction);
    connect(openAction, &QAction::triggered, this, [this]() { openFile(); });

    auto *saveAction = new QAction(this);
    saveAction->setObjectName(QStringLiteral("actionSave"));
    saveAction->setShortcut(QKeySequence::Save);
    saveAction->setShortcutContext(Qt::WindowShortcut);
    addAction(saveAction);
    connect(saveAction, &QAction::triggered, this, [this]() { saveFile(); });

    auto *saveAsAction = new QAction(this);
    saveAsAction->setObjectName(QStringLiteral("actionSaveAs"));
    saveAsAction->setShortcut(QKeySequence::SaveAs);
    saveAsAction->setShortcutContext(Qt::WindowShortcut);
    addAction(saveAsAction);
    connect(saveAsAction, &QAction::triggered, this, [this]() { saveFileAs(); });
}

bool MainWindow::loadFromPath(const QString &path, QString *error)
{
    FileLoader::Load loaded;
    QString localError;
    QString *outError = error != nullptr ? error : &localError;
    if (!FileLoader::load(path, &loaded, outError)) {
        return false;
    }
    m_document->setUtf8(loaded.utf8, loaded.lineEnding);
    m_document->setPath(path);
    m_document->setDirty(false);
    applyEditorPolicy();
    const QSignalBlocker blocker(m_editor);
    m_editor->setPlainText(m_document->text());
    m_editor->document()->setModified(false);
    applyEditorPolicy();
    return true;
}

bool MainWindow::saveToPath(const QString &path, QString *error)
{
    QString localError;
    QString *outError = error != nullptr ? error : &localError;
    const QByteArray bytes = editorBytes();
    if (!SafeWrite::write(path, bytes, outError)) {
        return false;
    }
    FileLoader::LineEnding ending = m_document->lineEnding();
    FileLoader::analyze(bytes, &ending, nullptr);
    m_document->setUtf8(bytes, ending);
    m_document->setPath(path);
    m_document->setDirty(false);
    m_editor->document()->setModified(false);
    applyEditorPolicy();
    return true;
}

QString MainWindow::sizeModeNotice() const
{
    return m_document->sizeModeNotice();
}

int MainWindow::undoLimit() const
{
    return m_document->undoLimit();
}

bool MainWindow::highlightingEnabled() const
{
    return m_document->highlightingEnabled();
}

QString MainWindow::documentPath() const
{
    return m_document->path();
}

void MainWindow::openFile()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!loadFromPath(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
    }
}

void MainWindow::saveFile()
{
    if (m_document->path().isEmpty()) {
        saveFileAs();
        return;
    }
    QString error;
    if (!saveToPath(m_document->path(), &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
    }
}

void MainWindow::saveFileAs()
{
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save As"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!saveToPath(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
    }
}

void MainWindow::applyEditorPolicy()
{
    QTextDocument *doc = m_editor->document();
    doc->setMaximumBlockCount(0);
    if (m_document->sizeMode() == Document::SizeMode::Fast) {
        m_editor->setUndoRedoEnabled(false);
        doc->setUndoRedoEnabled(false);
        doc->clearUndoRedoStacks();
        m_editor->setProperty("sizeModeNotice", m_document->sizeModeNotice());
        m_editor->setStatusTip(m_document->sizeModeNotice());
    } else {
        m_editor->setUndoRedoEnabled(true);
        doc->setUndoRedoEnabled(true);
        m_editor->setProperty("sizeModeNotice", QString());
        m_editor->setStatusTip(QString());
    }
}

QByteArray MainWindow::editorBytes() const
{
    return FileLoader::encode(
        m_editor->toPlainText(), m_document->lineEnding(), m_document->utf8());
}
