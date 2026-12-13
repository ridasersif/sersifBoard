/*
 * Sersif Board
 *
 * Serializable interface
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include "InputStreamException.h"

class ObjectInputStream;
class ObjectOutputStream;

const static char* const XML_VERSION_STR = "SrbStrm1:";

class Serializable {
public:
    virtual void serialize(ObjectOutputStream& out) const = 0;
    virtual void readSerialized(ObjectInputStream& in) = 0;

    virtual ~Serializable() = default;
};
