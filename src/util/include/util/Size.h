/*
 * Sersif Board
 *
 * A rectangular size
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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
