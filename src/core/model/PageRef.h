/*
 * Sersif Board
 *
 * A page reference, should only allocated on the stack
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <memory>

class SrbPage;

using PageRef = std::shared_ptr<SrbPage>;
using ConstPageRef = std::shared_ptr<const SrbPage>;
