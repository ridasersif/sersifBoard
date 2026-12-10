#include "IconNameHelper.h"

#include "control/settings/Settings.h"  // for Settings

IconNameHelper::IconNameHelper(Settings* settings): settings(settings) {}

auto IconNameHelper::iconName(const char* icon) const -> std::string {
    (void)this->settings;
    return std::string("srb-") + icon;
}
