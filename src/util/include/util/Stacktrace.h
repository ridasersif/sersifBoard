/*
 * Sersif Board
 *
 * Prints a Stacktrace
 *
 * Copyright (C) 2026 Rida Sersif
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
