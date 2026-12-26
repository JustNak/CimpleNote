#include "cimplenote_build_id.h"
#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QString>
#include <QStyleHints>
#include <QtWidgets/qtestsupport_widgets.h>

#include <cstdio>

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

bool argumentIs(const QStringList &arguments, const char *flag)
{
    const QString needle = QString::fromLatin1(flag);
    for (const QString &argument : arguments) {
        if (argument == needle) {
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

int runVersion()
{
    const QString line = QStringLiteral("CimpleNote ")
        + QLatin1String(qVersion())
        + QStringLiteral(" git ")
        + QStringLiteral(CIMPLENOTE_GIT_SHA);
    if (!writeStdoutLine(line)) {
        return 1;
    }
    return 0;
}

int runSmoke(MainWindow &window)
{
    if (!QTest::qWaitForWindowExposed(&window, 10000)) {
        return 1;
    }
    const QString line = QStringLiteral("CimpleNote smoke: shown title=") + window.windowTitle();
    if (line != QStringLiteral("CimpleNote smoke: shown title=Untitled - CimpleNote")) {
        return 1;
    }
    if (!writeStdoutLine(line)) {
        return 1;
    }
    const QByteArray platform = QGuiApplication::platformName().toUtf8();
    std::fprintf(stderr, "platformName=%s\n", platform.constData());
    std::fflush(stderr);
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    // --version must not open a platform plugin or need a display.
    for (int index = 1; index < argc; ++index) {
        if (qstrcmp(argv[index], "--version") == 0) {
            QCoreApplication application(argc, argv);
            return runVersion();
        }
    }
    QApplication application(argc, argv);
    QApplication::setStyle("Fusion");
    Theme::apply(application.styleHints()->colorScheme());
    QObject::connect(application.styleHints(), &QStyleHints::colorSchemeChanged, Theme::apply);
    const QStringList arguments = application.arguments();
    const bool smoke = argumentIs(arguments, "--smoke");
    MainWindow window;
    window.show();
    if (smoke) {
        return runSmoke(window);
    }
    return application.exec();
}
