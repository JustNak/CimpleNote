#include "MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QString>
#include <QtWidgets/qtestsupport_widgets.h>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

bool argumentIsSmoke(const QStringList &arguments)
{
    for (const QString &argument : arguments) {
        if (argument == QLatin1String("--smoke")) {
            return true;
        }
    }
    return false;
}

bool writeStdoutLine(const QString &line)
{
    const QByteArray bytes = line.toUtf8() + '\n';
#ifdef Q_OS_WIN
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output == nullptr || output == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const DWORD size = static_cast<DWORD>(bytes.size());
    if (WriteFile(output, bytes.constData(), size, &written, nullptr) == FALSE) {
        return false;
    }
    return written == size;
#else
    QFile output;
    if (!output.open(stdout, QIODevice::WriteOnly | QIODevice::Unbuffered)) {
        return false;
    }
    const qint64 written = output.write(bytes);
    return written == static_cast<qint64>(bytes.size());
#endif
}

int runSmoke(MainWindow &window)
{
    if (!QTest::qWaitForWindowExposed(&window, 10000)) {
        return 1;
    }
    const QString line = QStringLiteral("CimpleNote smoke: shown title=") + window.windowTitle();
    if (line != QStringLiteral("CimpleNote smoke: shown title=CimpleNote")) {
        return 1;
    }
    if (!writeStdoutLine(line)) {
        return 1;
    }
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    const bool smoke = argumentIsSmoke(application.arguments());
    MainWindow window;
    window.show();
    if (smoke) {
        return runSmoke(window);
    }
    return application.exec();
}
