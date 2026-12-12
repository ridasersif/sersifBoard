/*
 * Sersif Board
 *
 * A page reference, should only allocated on the stack
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */
#pragma once

#include <memory>

class SrbPage;

using PageRef = std::shared_ptr<SrbPage>;
using ConstPageRef = std::shared_ptr<const SrbPage>;
