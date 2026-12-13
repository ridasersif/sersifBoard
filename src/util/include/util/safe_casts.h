/*
 * Sersif Board
 *
 * Safe integer and floating-point cast utilities
 *
 * Copyright (C) 2026 Rida Sersif
 *
 */

#pragma once

#include <cmath>
#include <type_traits>
#include <utility>

#include "util/Assert.h"

template <typename To, typename From>
[[maybe_unused]] [[nodiscard]] constexpr auto is_safely_castable(From from) -> bool {
    using Big = decltype(from * std::declval<To>());
    auto to = static_cast<To>(from);
    return Big(to) == Big(from) && ((to < 0 && from < 0) || (to >= 0 && from >= 0));
}

template <typename To, typename From>
[[maybe_unused]] [[nodiscard]] constexpr auto strict_cast(From from) -> To {
    srb_assert(is_safely_castable<To>(from));
    return static_cast<To>(from);
}

template <typename Integral>
[[maybe_unused]] [[nodiscard]] constexpr auto as_signed(Integral i)
        -> std::make_signed_t<std::remove_cv_t<std::remove_reference_t<Integral>>> {
    return static_cast<std::make_signed_t<std::remove_cv_t<std::remove_reference_t<Integral>>>>(i);
}

template <typename Integral>
[[maybe_unused]] [[nodiscard]] constexpr auto as_unsigned(Integral i)
        -> std::make_unsigned_t<std::remove_cv_t<std::remove_reference_t<Integral>>> {
    return static_cast<std::make_unsigned_t<std::remove_cv_t<std::remove_reference_t<Integral>>>>(i);
}

template <typename Integral>
[[maybe_unused]] [[nodiscard]] constexpr auto as_signed_strict(Integral i)
        -> std::make_signed_t<std::remove_cv_t<std::remove_reference_t<Integral>>> {
    auto rv = static_cast<std::make_signed_t<std::remove_cv_t<std::remove_reference_t<Integral>>>>(i);
    srb_assert((i < 0 && rv < 0) || (i >= 0 && rv >= 0));
    return rv;
}

template <typename Integral>
[[maybe_unused]] [[nodiscard]] constexpr auto as_unsigned_strict(Integral i)
        -> std::make_unsigned_t<std::remove_cv_t<std::remove_reference_t<Integral>>> {
    srb_assert(i > 0);
    return static_cast<std::make_unsigned_t<std::remove_cv_t<std::remove_reference_t<Integral>>>>(i);
}

template <typename Integral, typename Float>
inline auto round_cast(Float f) -> Integral {
    auto rv0 = std::lround(f);
    auto rv1 = static_cast<Integral>(rv0);
    srb_assert(rv0 == rv1);
    return rv1;
}

template <typename Integral, typename Float>
inline auto ceil_cast(Float f) -> Integral {
    auto rv0 = std::ceil(f);
    auto rv1 = Integral(rv0);
    srb_assert(rv0 == static_cast<Float>(rv1));
    return rv1;
}

template <typename Integral, typename Float>
inline auto floor_cast(Float f) -> Integral {
    auto rv0 = std::floor(f);
    auto rv1 = Integral(rv0);
    srb_assert(rv0 == static_cast<Float>(rv1));
    return rv1;
}

namespace srb {
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
using std::to_underlying;
#else
template <class Enum>
constexpr std::underlying_type_t<Enum> to_underlying(Enum e) noexcept {
    return static_cast<std::underlying_type_t<Enum>>(e);
}
#endif
}  // namespace srb

#if defined __has_include && !defined(SRB_USE_STD_BIT_CAST)
#if __has_include(<bit>)
#include <bit>
#if defined(__cpp_lib_bit_cast) && __cpp_lib_bit_cast >= 201806L
#define SRB_USE_STD_BIT_CAST 1
#endif
#endif
#endif

#if defined(SRB_USE_STD_BIT_CAST) && SRB_USE_STD_BIT_CAST == 1
namespace srb::util {
using std::bit_cast;
}  // namespace srb::util
#else
#include <cstring>

namespace srb::util {
/**
 * A backport from C++20 of std::bit_cast()
 */
template <class To, class From>
inline std::enable_if_t<
        sizeof(To) == sizeof(From) && std::is_trivially_copyable_v<From> && std::is_trivially_copyable_v<To>, To>
        // constexpr support needs compiler magic
        bit_cast(const From& src) noexcept {
    static_assert(std::is_trivially_constructible_v<To>,
                  "backport of bit_cast requires destination type to be trivially constructible");
    To dst;
    std::memcpy(&dst, &src, sizeof(To));
    return dst;
}
}  // namespace srb::util
#endif

// static_assert(is_safely_castable<int>(std::numeric_limits<size_t>::max()) == false);
// static_assert(is_safely_castable<int>(std::numeric_limits<int64_t>::min()) == false);
// static_assert(is_safely_castable<int>(std::numeric_limits<double>::min()) == false);
// static_assert(is_safely_castable<int>(std::numeric_limits<float>::min()) == false);
// static_assert(is_safely_castable<int>(size_t(std::numeric_limits<int>::max())));
// static_assert(is_safely_castable<int>(int64_t(std::numeric_limits<int>::min())));
// static_assert(is_safely_castable<int>(double(std::numeric_limits<int>::min())));
