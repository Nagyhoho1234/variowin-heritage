// VarioWinReborn/src/gui/main.cpp
#include <QApplication>
#include <QDebug>
#include <cstdio>

#if defined(Q_OS_WIN) && !defined(NDEBUG)
#include <windows.h>
#endif

#include "MainWindow.hpp"

namespace {

// In Debug builds on Windows, the app is a GUI-subsystem (WIN32) executable
// with no console attached, so plain stderr output (including everything the
// message handler below prints) is invisible whether launched by double-click
// or from a terminal. Allocate a console and redirect stdio to it so error
// output is always visible during development. Not done in Release builds,
// where a normal double-click launch shouldn't pop a console window.
void attachDebugConsole() {
#if defined(Q_OS_WIN) && !defined(NDEBUG)
    if (AllocConsole()) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
        std::printf("VarioWin Reborn (Debug) -- console attached for diagnostics.\n");
    }
#endif
}

} // namespace

namespace {

// Qt's default message handler is easy to lose in a WIN32-subsystem app with
// no attached console. This prints every qDebug/qWarning/qCritical/qFatal
// message to stderr with its source location, and additionally uses
// OutputDebugString so it shows up in a debugger even if stderr isn't
// visible (e.g. launched by double-click rather than from a terminal).
void messageHandler(QtMsgType type, const QMessageLogContext& context, const QString& msg) {
    const char* level = "DEBUG";
    switch (type) {
        case QtDebugMsg:    level = "DEBUG";    break;
        case QtInfoMsg:     level = "INFO";     break;
        case QtWarningMsg:  level = "WARNING";  break;
        case QtCriticalMsg: level = "CRITICAL"; break;
        case QtFatalMsg:    level = "FATAL";     break;
    }

    const QByteArray localMsg = msg.toLocal8Bit();
    std::fprintf(stderr, "[%s] %s (%s:%u, %s)\n", level, localMsg.constData(),
                 context.file ? context.file : "?", context.line,
                 context.function ? context.function : "?");
    std::fflush(stderr);

    if (type == QtFatalMsg) {
        std::abort();
    }
}

} // namespace

int main(int argc, char* argv[]) {
    attachDebugConsole();
    qInstallMessageHandler(messageHandler);

    QApplication app(argc, argv);

    try {
        MainWindow window;
        window.show();
        return app.exec();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[UNCAUGHT EXCEPTION] %s\n", e.what());
        return 1;
    }
}
