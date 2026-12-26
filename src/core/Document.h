#ifndef CIMPLENOTE_DOCUMENT_H
#define CIMPLENOTE_DOCUMENT_H

#include "../storage/FileLoader.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtGlobal>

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

    explicit Document(QObject *parent = nullptr);

    QString path() const;
    void setPath(const QString &path);

    QByteArray utf8() const;
    QString text() const;
    void setUtf8(QByteArray bytes, FileLoader::LineEnding lineEnding);
    void setText(const QString &text);

    FileLoader::LineEnding lineEnding() const;
    void setLineEnding(FileLoader::LineEnding lineEnding);

    bool isDirty() const;
    void setDirty(bool dirty);

    SizeMode sizeMode() const;
    QString sizeModeNotice() const;
    bool highlightingEnabled() const;
    int undoLimit() const;
    qint64 byteCount() const;

    static SizeMode sizeModeForByteCount(qint64 byteCount);

signals:
    void dirtyChanged(bool dirty);
    void sizeModeChanged(Document::SizeMode sizeMode);

private:
    void applySizeMode();

    QString m_path;
    QByteArray m_utf8;
    FileLoader::LineEnding m_lineEnding = FileLoader::LineEnding::Lf;
    bool m_dirty = false;
    SizeMode m_sizeMode = SizeMode::Normal;
};

#endif
