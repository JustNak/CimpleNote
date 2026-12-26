#include "Document.h"

#include <utility>

Document::Document(QObject *parent)
    : QObject(parent)
{
}

QString Document::path() const
{
    return m_path;
}

void Document::setPath(const QString &path)
{
    m_path = path;
}

QByteArray Document::utf8() const
{
    return m_utf8;
}

QString Document::text() const
{
    return QString::fromUtf8(m_utf8);
}

void Document::setUtf8(QByteArray bytes, FileLoader::LineEnding lineEnding)
{
    m_utf8 = std::move(bytes);
    m_lineEnding = lineEnding;
    applySizeMode();
}

void Document::setText(const QString &text)
{
    m_utf8 = FileLoader::encode(text, m_lineEnding);
    applySizeMode();
}

FileLoader::LineEnding Document::lineEnding() const
{
    return m_lineEnding;
}

void Document::setLineEnding(FileLoader::LineEnding lineEnding)
{
    if (m_lineEnding == lineEnding) {
        return;
    }
    const QString current = text();
    m_lineEnding = lineEnding;
    m_utf8 = FileLoader::encode(current, m_lineEnding);
    applySizeMode();
}

bool Document::isDirty() const
{
    return m_dirty;
}

void Document::setDirty(bool dirty)
{
    if (m_dirty == dirty) {
        return;
    }
    m_dirty = dirty;
    emit dirtyChanged(m_dirty);
}

Document::SizeMode Document::sizeMode() const
{
    return m_sizeMode;
}

QString Document::sizeModeNotice() const
{
    if (m_sizeMode != SizeMode::Fast) {
        return {};
    }
    return QStringLiteral("This file is 50 MB or larger. Highlighting is off and undo is limited.");
}

bool Document::highlightingEnabled() const
{
    return m_sizeMode != SizeMode::Fast;
}

int Document::undoLimit() const
{
    if (m_sizeMode == SizeMode::Fast) {
        return 1;
    }
    return -1;
}

qint64 Document::byteCount() const
{
    return static_cast<qint64>(m_utf8.size());
}

Document::SizeMode Document::sizeModeForByteCount(qint64 byteCount)
{
    if (byteCount < largeThresholdBytes()) {
        return SizeMode::Normal;
    }
    if (byteCount < fastThresholdBytes()) {
        return SizeMode::Large;
    }
    return SizeMode::Fast;
}

void Document::applySizeMode()
{
    const SizeMode next = sizeModeForByteCount(byteCount());
    if (m_sizeMode == next) {
        return;
    }
    m_sizeMode = next;
    emit sizeModeChanged(m_sizeMode);
}

#include "moc_Document.cpp"
