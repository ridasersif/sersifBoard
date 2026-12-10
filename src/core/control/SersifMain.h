/*
 * Sersif Board
 *
 * Sersif Board main entry, commandline parser
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once




namespace SersifMain {
auto run(int argc, char** argv) -> int;
void initLocalisation();
}
