/*
 * Sersif Board
 *
 * The main application
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2
 */

#include "control/CrashHandler.h"  // for installCrashHandlers
#include "control/SersifMain.h"   // for run

#ifdef __APPLE__
#include "osx/setup-env.h"
#endif

#ifdef _WIN32
#include <cstdio>
#include <cstdlib>

#include <glib.h>
#include <windows.h>

#include "win32/console.h"
#endif

auto main(int argc, char* argv[]) -> int {
#ifdef _WIN32
    guint deferredConsoleTimerId = 0;
    if (GetConsoleWindow() == nullptr) {
        if (argc > 1) {
            HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
            const bool stdoutValid =
                    (hOut != nullptr && hOut != INVALID_HANDLE_VALUE && GetFileType(hOut) != FILE_TYPE_UNKNOWN);
            if (!stdoutValid && AttachConsole(ATTACH_PARENT_PROCESS)) {
                FILE* fp = nullptr;
                freopen_s(&fp, "CONOUT$", "w", stdout);
                freopen_s(&fp, "CONOUT$", "w", stderr);
            }
        }
        // Defer hidden console creation until after window show so GUI startup has zero cmd.exe stall
        // while keeping LaTeX gspawn-win64-helper console-flash suppression.
        deferredConsoleTimerId = g_timeout_add(
                500,
                +[](gpointer data) -> gboolean {
                    auto* idPtr = static_cast<guint*>(data);
                    *idPtr = 0;
                    attachConsole();
                    return G_SOURCE_REMOVE;
                },
                &deferredConsoleTimerId);
    }
#endif

    // init crash handler
    installCrashHandlers();

#ifdef DEV_CALL_LOG
    Log::initlog();
#endif

#ifdef _WIN32
    // Switch to the FontConfig backend for Pango - See #3371
    _putenv_s("PANGOCAIRO_BACKEND", "fc");
#endif

#ifdef __APPLE__
    // Setup the environment variables, in particular so that the pixbuf loaders are found
    setupEnvironment();
#endif

    // Use this two line to test the crash handler...
    // int* crash = nullptr;
    // *crash = 0;

    int result = SersifMain::run(argc, argv);

#ifdef _WIN32
    if (deferredConsoleTimerId != 0) {
        g_source_remove(deferredConsoleTimerId);
        deferredConsoleTimerId = 0;
    }
#endif

#ifdef DEV_CALL_LOG
    Log::closelog();
#endif

    return result;
}
