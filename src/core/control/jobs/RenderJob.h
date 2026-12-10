/*
 * Sersif Board
 *
 * A job which redraws a page or a page region
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cairo.h>    // for cairo_surface_t
#include <gtk/gtk.h>  // for GtkWidget

#include "Job.h"  // for Job, JobType

class SrbPageView;
namespace srb::util {
template <class T>
class Rectangle;
}  // namespace srb::util

class RenderJob: public Job {
public:
    RenderJob(SrbPageView* view);

protected:
    ~RenderJob() override = default;

public:
    JobType getType() override;

    void* getSource() override;

    void run() override;

private:
    void repaintPage() const;

    void repaintPageArea(double x1, double y1, double x2, double y2) const;

    void rerenderRectangle(srb::util::Rectangle<double> const& rect);

    void renderToBuffer(cairo_t* cr) const;

private:
    SrbPageView* view;
};
