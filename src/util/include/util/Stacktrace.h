/*
 * Sersif Board
 *
 * Prints a Stacktrace
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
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
