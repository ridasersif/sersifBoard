/*
 * Sersif Board
 *
 * An array indexed by a CONTIGUOUS scoped enum from 0 to ENUMERATOR_COUNT-1
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <array>
#include <type_traits>

#include "util/Assert.h"
#include "util/safe_casts.h"  // for to_underlying Todo(cpp23) use <utility>


template <class T, typename enum_class,
          std::enable_if_t<std::is_enum_v<enum_class> && std::is_unsigned_v<std::underlying_type_t<enum_class>> &&
                                   !std::is_convertible_v<enum_class, std::underlying_type_t<enum_class>>,
                           bool> = true>
class EnumIndexedArray: private std::array<T, srb::to_underlying(enum_class::ENUMERATOR_COUNT)> {
public:
    using underlying_array_type = std::array<T, srb::to_underlying(enum_class::ENUMERATOR_COUNT)>;

    template <typename... Args>
    constexpr EnumIndexedArray(Args&&... args): underlying_array_type{std::forward<Args>(args)...} {};

    constexpr T& operator[](enum_class value) {
        srb_assert(value < enum_class::ENUMERATOR_COUNT);
        return underlying_array_type::operator[](srb::to_underlying(value));
    }
    constexpr const T& operator[](enum_class value) const {
        srb_assert(value < enum_class::ENUMERATOR_COUNT);
        return underlying_array_type::operator[](srb::to_underlying(value));
    }
    using underlying_array_type::begin;
    using underlying_array_type::end;
};
