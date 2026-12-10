#include "FormatDefinitions.h"

#include "util/Util.h"  // for DPI_NORMALIZATION_FACTOR

const FormatUnits SRB_UNITS[] = {{"cm", 28.346}, {"in", Util::DPI_NORMALIZATION_FACTOR}, {"points", 1.0}};

const int SRB_UNIT_COUNT = sizeof(SRB_UNITS) / sizeof(FormatUnits);
