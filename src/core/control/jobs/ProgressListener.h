/*
 * Sersif Board
 *
 * Interface for progress state
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

class ProgressListener {
public:
    virtual void setMaximumState(size_t max) = 0;
    virtual void setCurrentState(size_t state) = 0;

    virtual ~ProgressListener(){};
};

class DummyProgressListener: public ProgressListener {
public:
    void setMaximumState(size_t max) override{};
    void setCurrentState(size_t state) override{};

    ~DummyProgressListener() override{};
};
