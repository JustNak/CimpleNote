#ifndef CIMPLENOTE_DOCUMENT_H
#define CIMPLENOTE_DOCUMENT_H

#include "../storage/FileLoader.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtGlobal>

#include <utility>

class Document : public QObject
{
    Q_OBJECT

public:
    enum class SizeMode {
        Normal,
        Large,
        Fast
    };

    static constexpr qint64 largeThresholdBytes()
    {
        return static_cast<qint64>(10) * 1024 * 1024;
    }

    static constexpr qint64 fastThresholdBytes()
    {
        return static_cast<qint64>(50) * 1024 * 1024;
    }

    explicit Document(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    QString path() const
    {
        return m_path;
    }

    void setPath(const QString &path)
    {
        m_path = path;
    }

    QByteArray utf8() const
    {
        return m_utf8;
    }

    QString text() const
    {
        return QString::fromUtf8(m_utf8);
    }

    void setUtf8(QByteArray bytes, FileLoader::LineEnding lineEnding)
    {
        m_utf8 = std::move(bytes);
        m_lineEnding = lineEnding;
        applySizeMode();
    }

    void setText(const QString &text)
    {
        m_utf8 = FileLoader::encode(text, m_lineEnding, m_utf8);
        applySizeMode();
    }

    FileLoader::LineEnding lineEnding() const
    {
        return m_lineEnding;
    }

    void setLineEnding(FileLoader::LineEnding lineEnding)
    {
        if (m_lineEnding == lineEnding) {
            return;
        }
        const QString current = text();
        m_lineEnding = lineEnding;
        m_utf8 = FileLoader::encode(current, m_lineEnding, m_utf8);
        applySizeMode();
    }

    bool isDirty() const
    {
        return m_dirty;
    }

    void setDirty(bool dirty)
    {
        if (m_dirty == dirty) {
            return;
        }
        m_dirty = dirty;
        emit dirtyChanged(m_dirty);
    }

    SizeMode sizeMode() const
    {
        return m_sizeMode;
    }

    QString sizeModeNotice() const
    {
        if (m_sizeMode != SizeMode::Fast) {
            return {};
        }
        return QStringLiteral("This file is 50 MB or larger. Highlighting is off and undo is limited.");
    }

    bool highlightingEnabled() const
    {
        return m_sizeMode != SizeMode::Fast;
    }

    int undoLimit() const
    {
        if (m_sizeMode == SizeMode::Fast) {
            return 1;
        }
        return -1;
    }

    qint64 byteCount() const
    {
        return static_cast<qint64>(m_utf8.size());
    }

    static SizeMode sizeModeForByteCount(qint64 byteCount)
    {
        if (byteCount < largeThresholdBytes()) {
            return SizeMode::Normal;
        }
        if (byteCount < fastThresholdBytes()) {
            return SizeMode::Large;
        }
        return SizeMode::Fast;
    }

signals:
    void dirtyChanged(bool dirty);
    void sizeModeChanged(Document::SizeMode sizeMode);

private:
    void applySizeMode()
    {
        const SizeMode next = sizeModeForByteCount(byteCount());
        if (m_sizeMode == next) {
            return;
        }
        m_sizeMode = next;
        emit sizeModeChanged(m_sizeMode);
    }

    QString m_path;
    QByteArray m_utf8;
    FileLoader::LineEnding m_lineEnding = FileLoader::LineEnding::Lf;
    bool m_dirty = false;
    SizeMode m_sizeMode = SizeMode::Normal;
};

#endif
