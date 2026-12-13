/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * Copyright (C) 2026 Rida Sersif
 *
 */

#ifndef SERSIFBOARD_GTKTEST_H
#define SERSIFBOARD_GTKTEST_H

#include <gtest/gtest.h>
#include <gtk/gtk.h>

class GtkTest: public ::testing::Test {
protected:
    GtkApplication* app;
    int argn;
    char** argv;

    virtual void runTest(GtkApplication* app) = 0;

    // Setting up the testing environment
    void SetUp() override;

    // This the callback in which the actual test is run
    // It needs to be a callback because it requires the GtkApplication to be running already.
    static void applicationCallback(GtkApplication* app, gpointer userData);
};

#endif  // SERSIFBOARD_GTKTEST_H
