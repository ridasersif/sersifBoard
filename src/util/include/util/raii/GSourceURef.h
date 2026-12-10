/*
 * Sersif Board
 *
 * RAII wrapper for g_source
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <glib-2.0/glib.h>

namespace srb::util {
struct GSourceURef {
    GSourceURef(unsigned int id = 0): id(id) {}
    GSourceURef(const GSourceURef&) = delete;
    GSourceURef(GSourceURef&&) = delete;  // Implement if needed
    GSourceURef& operator=(const GSourceURef&) = delete;
    GSourceURef& operator=(GSourceURef&&) = delete;  // Implement if needed
    GSourceURef& operator=(unsigned int newId) {
        if (id) {
            g_source_remove(id);
        }
        id = newId;
        return *this;
    }
    ~GSourceURef() {
        if (id) {
            g_source_remove(id);
        }
    }

    operator bool() const { return id != 0; }

    /// When the GSource is run
    void consume() { id = 0; }
    /// To cancel the callback
    void cancel() { *this = 0; }

private:
    unsigned int id = 0;  // handler id
};
};  // namespace srb::util
