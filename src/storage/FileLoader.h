#ifndef CIMPLENOTE_FILELOADER_H
#define CIMPLENOTE_FILELOADER_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

class FileLoader
{
public:
    enum class LineEnding {
        Lf,
        Crlf,
        Mixed
    };

    struct Load {
        QByteArray utf8;
        LineEnding lineEnding = LineEnding::Lf;
    };

    static constexpr qsizetype chunkBytes()
    {
        return 256 * 1024;
    }

    static bool load(const QString &path, Load *out, QString *error);
    static bool analyze(const QByteArray &utf8, LineEnding *lineEnding, QString *error);
    static QByteArray encode(const QString &text, LineEnding lineEnding);
    static QString lineEndingName(LineEnding lineEnding);

private:
    FileLoader() = delete;
};

inline QByteArray FileLoader::encode(const QString &text, LineEnding lineEnding)
{
    const QByteArray utf8 = text.toUtf8();
    if (lineEnding != LineEnding::Crlf) {
        return utf8;
    }

    qsizetype extra = 0;
    for (qsizetype i = 0; i < utf8.size(); ++i) {
        if (utf8.at(i) == '\n' && (i == 0 || utf8.at(i - 1) != '\r')) {
            ++extra;
        }
    }
    QByteArray out;
    out.resize(utf8.size() + extra);
    qsizetype o = 0;
    for (qsizetype i = 0; i < utf8.size(); ++i) {
        if (utf8.at(i) == '\n' && (i == 0 || utf8.at(i - 1) != '\r')) {
            out[o] = '\r';
            ++o;
        }
        out[o] = utf8.at(i);
        ++o;
    }
    return out;
}

inline QString FileLoader::lineEndingName(LineEnding lineEnding)
{
    switch (lineEnding) {
    case LineEnding::Lf:
        return QStringLiteral("LF");
    case LineEnding::Crlf:
        return QStringLiteral("CRLF");
    case LineEnding::Mixed:
        return QStringLiteral("Mixed");
    }
    return QStringLiteral("LF");
}

#endif
