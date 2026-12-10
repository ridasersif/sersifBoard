/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#include <config-test.h>
#include <gtest/gtest.h>

#include "control/SersifMain.h"

class TestEnvironment: public ::testing::Environment {
public:
    virtual void SetUp() {
        std::cout << "Setting up localisation for tests" << std::endl;
        SersifMain::initLocalisation();
    }
};

int main(int argc, char* argv[]) {
    ::testing::InitGoogleTest(&argc, argv);
    // gtest takes ownership of the TestEnvironment ptr - we don't delete it.
    ::testing::AddGlobalTestEnvironment(new TestEnvironment);
    return RUN_ALL_TESTS();
}
