/*
 * Sersif Board
 *
 * A job which is done in the GTK main thread, but the application is blocked
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include "Job.h"  // for Job, JobType

class Control;

class BlockingJob: public Job {
public:
    BlockingJob(Control* control, const std::string& name);

protected:
    ~BlockingJob() override;

public:
    void execute() override;

    JobType getType() override;

protected:
    Control* control;
};
