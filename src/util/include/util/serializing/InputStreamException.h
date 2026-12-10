/*
 * Sersif Board
 *
 * Input stream exception
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <exception>  // for exception
#include <string>     // for string


class InputStreamException: public std::exception {
public:
    InputStreamException(const std::string& message, const std::string& filename, int line);
    ~InputStreamException() override;

public:
    const char* what() const noexcept override;

private:
    std::string message;
};
