/*
 * Sersif Board
 *
 * Image Tool handler
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <memory>

#include "model/PageRef.h"
#include "util/Rectangle.h"

#include "filesystem.h"

class Control;
class Image;

class ImageHandler final {
public:
    ImageHandler(Control* control);
    ~ImageHandler();

public:
    /**
     * inserts an image scaled to the given size
     */
    void insertImageWithSize(PageRef page, const srb::util::Rectangle<double>& space);

    /// Creates the image from the given file
    [[nodiscard]] static auto createImageFromFile(const fs::path& path) -> std::unique_ptr<Image>;

    static bool addImageToDocument(std::unique_ptr<Image> img, PageRef page, Control* ctrl, bool addUndoAction);

    /// Position the image and insures it fits in the page (scaling down if needed)
    static void automaticScaling(Image& img, const srb::util::Point<double>& position, PageRef page);
    /// Position the image, gives it the provided size and insures it fits in the page (scaling down if needed)
    static void automaticScaling(Image& img, const srb::util::Rectangle<double>& frame, PageRef page);

    /// lets the user choose an image file, creates the image and calls the callback
    void chooseAndCreateImage(std::function<void(std::unique_ptr<Image>)> callback);

private:
    Control* control;
};
