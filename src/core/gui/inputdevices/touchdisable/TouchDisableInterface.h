/*
 * Sersif Board
 *
 * Interface for touch disable implementations
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once


class TouchDisableInterface {
public:
    TouchDisableInterface();
    virtual ~TouchDisableInterface();

public:
    virtual void enableTouch() = 0;
    virtual void disableTouch() = 0;
    virtual void init();

private:
};
