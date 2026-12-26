#ifndef CIMPLENOTE_SAFEWRITE_H
#define CIMPLENOTE_SAFEWRITE_H

#include <QByteArray>
#include <QString>

class SafeWrite
{
public:
    static constexpr const char *abortEnvVar()
    {
        return "CIMPLENOTE_SAFEWRITE_ABORT";
    }

    static bool write(const QString &path, const QByteArray &bytes, QString *error);

private:
    SafeWrite() = delete;
};

#endif
