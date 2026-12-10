/*
 * Sersif Board
 *
 * Prints a Stacktrace
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <iostream>

#include "filesystem.h"

class Stacktrace final {
private:
    Stacktrace();
    ~Stacktrace();

public:
    static void printStacktrace();
    static void printStacktrace(std::ostream& stream);
};
