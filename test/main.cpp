/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#include <config-test.h>
#include <gtest/gtest.h>

#if defined(__APPLE__) || defined(__linux__)
#include <csignal>
#include <execinfo.h>
#include <unistd.h>
#endif

#include "control/SersifMain.h"

#if defined(__APPLE__) || defined(__linux__)
static void testCrashSignalHandler(int sig) {
    void* frames[64];
    const int n = ::backtrace(frames, 64);
    ::backtrace_symbols_fd(frames, n, STDERR_FILENO);
    std::signal(sig, SIG_DFL);
    ::raise(sig);
}
#endif

class TestEnvironment: public ::testing::Environment {
public:
    virtual void SetUp() {
        std::cout << "Setting up localisation for tests" << std::endl;
        SersifMain::initLocalisation();
    }
};

int main(int argc, char* argv[]) {
#if defined(__APPLE__) || defined(__linux__)
    std::signal(SIGSEGV, testCrashSignalHandler);
    std::signal(SIGBUS, testCrashSignalHandler);
    std::signal(SIGABRT, testCrashSignalHandler);
#endif
    ::testing::InitGoogleTest(&argc, argv);
    // gtest takes ownership of the TestEnvironment ptr - we don't delete it.
    ::testing::AddGlobalTestEnvironment(new TestEnvironment);
    return RUN_ALL_TESTS();
}
