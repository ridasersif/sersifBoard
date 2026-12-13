/*
 * Sersif Board
 *
 * Identity function
 *
 * Copyright (C) 2026 Rida Sersif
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
