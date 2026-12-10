/*
 * Sersif Board
 *
 * A font with a name and a size
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string

#include "util/serializing/Serializable.h"  // for Serializable

class ObjectInputStream;
class ObjectOutputStream;


class SrbFont: public Serializable {
public:
    SrbFont() = default;
    SrbFont(std::string name, double size);
    SrbFont(const SrbFont&) = default;
    SrbFont(SrbFont&&) = default;
    ~SrbFont() override = default;

    SrbFont& operator=(const SrbFont&) = default;
    SrbFont& operator=(SrbFont&&) = default;

    inline bool operator==(const SrbFont& o) const { return size == o.size && name == o.name; }

    /**
     * Set this from a Pango-style font description.
     * E.g.
     *   Serif 12
     * sets this' size to 12 and this font's name to Serif.
     *
     * @param description Pango-style font description.
     */
    explicit SrbFont(const char* description);
    SrbFont& operator=(const std::string& description);

public:
    const std::string& getName() const;
    void setName(std::string name);

    double getSize() const;
    void setSize(double size);

    /**
     * @return The Pango-style string that represents this
     * font.
     */
    std::string asString() const;

public:
    // Serialize interface
    void serialize(ObjectOutputStream& out) const override;
    void readSerialized(ObjectInputStream& in) override;

private:
    void updateFontDesc();

private:
    std::string name;
    double size = 0;
};
