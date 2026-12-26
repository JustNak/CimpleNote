#include "MainWindow.h"

#include "../storage/FileLoader.h"

#include <QAction>
#include <QFile>
#include <QFileDialog>
#include <QKeySequence>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QStringDecoder>

#include <limits>

namespace {

bool fileIsCrlf(const QByteArray &bytes)
{
    bool sawLf = false;
    bool sawCrlf = false;
    bool sawLoneCr = false;
    bool prevCr = false;
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        const char ch = bytes.at(i);
        if (ch == '\n') {
            if (prevCr) {
                sawCrlf = true;
                prevCr = false;
            } else {
                sawLf = true;
            }
            continue;
        }
        if (prevCr) {
            sawLoneCr = true;
            prevCr = false;
        }
        if (ch == '\r') {
            prevCr = true;
        }
    }
    if (prevCr) {
        sawLoneCr = true;
    }
    return sawCrlf && !sawLf && !sawLoneCr;
}

bool readAllChunked(const QString &path, QByteArray *out, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return false;
    }
    const qint64 size = file.size();
    if (size < 0 || size > static_cast<qint64>(std::numeric_limits<qsizetype>::max())) {
        *error = QStringLiteral("file is too large to load");
        return false;
    }
    out->resize(static_cast<qsizetype>(size));
    qsizetype offset = 0;
    while (offset < out->size()) {
        qsizetype remaining = out->size() - offset;
        if (remaining > FileLoader::chunkBytes()) {
            remaining = FileLoader::chunkBytes();
        }
        const qint64 got = file.read(out->data() + offset, remaining);
        if (got <= 0) {
            *error = file.errorString();
            out->clear();
            return false;
        }
        offset += static_cast<qsizetype>(got);
    }
    return true;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_editor(new QPlainTextEdit(this))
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

void MainWindow::openFile()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open"));
    if (path.isEmpty()) {
        return;
    }

    QByteArray bytes;
    QString error;
    if (!readAllChunked(path, &bytes, &error)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), error);
        return;
    }

    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder(bytes);
    if (decoder.hasError()) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), QStringLiteral("invalid UTF-8"));
        return;
    }

    m_path = path;
    m_crlf = fileIsCrlf(bytes);
    m_editor->setPlainText(text);
    m_editor->document()->setModified(false);
}

void MainWindow::saveFile()
{
    if (m_path.isEmpty()) {
        saveFileAs();
        return;
    }
    saveToPath(m_path);
}

void MainWindow::saveFileAs()
{
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save As"));
    if (path.isEmpty()) {
        return;
    }
    if (saveToPath(path)) {
        m_path = path;
    }
}

bool MainWindow::saveToPath(const QString &path)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), file.errorString());
        return false;
    }
    const QByteArray bytes = encodeEditorBytes();
    if (file.write(bytes) != static_cast<qint64>(bytes.size())) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), file.errorString());
        return false;
    }
    if (!file.commit()) {
        QMessageBox::warning(this, QStringLiteral("CimpleNote"), file.errorString());
        return false;
    }
    m_editor->document()->setModified(false);
    return true;
}

QByteArray MainWindow::encodeEditorBytes() const
{
    const FileLoader::LineEnding ending = m_crlf ? FileLoader::LineEnding::Crlf
                                                 : FileLoader::LineEnding::Lf;
    return FileLoader::encode(m_editor->toPlainText(), ending);
}
