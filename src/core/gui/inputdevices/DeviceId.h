/*
 * Sersif Board
 *
 * Device identifier
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <gdk/gdk.h>

struct DeviceId {
    constexpr DeviceId() = default;
    explicit DeviceId(const GdkDevice* id);
    void reset(const GdkDevice* id = nullptr);
    explicit operator bool() const;
    bool operator==(const DeviceId& o) const;
    bool operator!=(const DeviceId& o) const;

private:
    const void* id = nullptr;
    bool trackpointOrTouchpad = false;
};
