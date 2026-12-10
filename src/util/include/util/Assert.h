/*
 * Sersif Board
 *
 * assert
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <string>

#ifdef NDEBUG
#define srb_assert(expr) static_cast<void>(0)
#define srb_assert_message(expr, msg) static_cast<void>(0)
#else
namespace srb::util {
[[noreturn]] void assertFailure(const char* expr, const std::string& msg, const char* fileName, int line,
                                const char* funcName);
};

#define srb_assert_message(expr, msg)                 \
    (static_cast<bool>(expr) ? static_cast<void>(0) : \
                               srb::util::assertFailure(#expr, msg, __FILE__, __LINE__, __func__))
#define srb_assert(expr) srb_assert_message(expr, "")
#endif
