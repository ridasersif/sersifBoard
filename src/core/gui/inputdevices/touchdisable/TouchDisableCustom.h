/*
 * Sersif Board
 *
 * Interface for touch disable implementations
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string

#include "TouchDisableInterface.h"  // for TouchDisableInterface


class TouchDisableCustom: public TouchDisableInterface {
public:
    TouchDisableCustom(std::string enableCommand, std::string disableCommand);
    ~TouchDisableCustom() override;

public:
    void enableTouch() override;
    void disableTouch() override;

private:
    std::string enableCommand;
    std::string disableCommand;
};
