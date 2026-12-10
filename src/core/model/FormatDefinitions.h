/*
 * Sersif Board
 *
 * Abstract gui class, which loads the glade objcts
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

typedef struct {
    const char* name;
    const double scale;
} FormatUnits;

extern const FormatUnits SRB_UNITS[];
extern const int SRB_UNIT_COUNT;
