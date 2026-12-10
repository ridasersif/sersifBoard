/*
 * Sersif Board
 *
 * Identity function
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

namespace srb::util {

inline namespace raii {
namespace specialization {
template <typename T>  // Todo(cpp20): use std:identity() and remove this header
constexpr auto identity = [](T* p) { return p; };
};
};  // namespace raii
};  // namespace srb::util
