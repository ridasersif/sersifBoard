/*
 * Sersif Board
 *
 * A rectangular size
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

namespace srb::util {
template <class T>
struct Size {
    constexpr bool operator==(const Size<T>&) const = default;
    T width{};
    T height{};
};
}  // namespace srb::util
