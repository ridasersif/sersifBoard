/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include <config-test.h>
#include <gtest/gtest.h>

#include "model/Image.h"
#include "util/serializing/BinObjectEncoding.h"
#include "util/serializing/ObjectInputStream.h"
#include "util/serializing/ObjectOutputStream.h"

#include "filesystem.h"


TEST(Image, testGetImageApplyOrientation) {
    auto image = Image();

    // Image width is 500px and height 130px - but has exif data saying image should be
    // rotated 90 deg CW to have correct orientation.
    std::ifstream imageFile{fs::path(GET_TESTFILE(u8"images/r90.jpg")), std::ios::binary};
    auto imageData = std::string(std::istreambuf_iterator<char>(imageFile), {});

    GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
    gdk_pixbuf_loader_write(loader, reinterpret_cast<const guchar*>(imageData.c_str()), imageData.length(), nullptr);
    gdk_pixbuf_loader_close(loader, nullptr);

    GdkPixbuf* pixbuf = gdk_pixbuf_loader_get_pixbuf(loader);

    // Image size before  orientation
    auto origImageSize = srb::util::Size<double>(gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf));
    auto rotatedImageSize = srb::util::Size<double>(origImageSize.height, origImageSize.width);
    g_object_unref(loader);

    image.setImage(imageData);

    // getImage render the image in a cairo surface
    auto surface = image.getImage();

    // Test image now have the correct size - which is the image has been rotated.
    EXPECT_EQ(image.getNaturalSize(), rotatedImageSize);
    EXPECT_EQ(image.getNaturalSize(), srb::util::Size<double>(130, 500));
    EXPECT_EQ(srb::util::Size<double>(cairo_image_surface_get_width(surface), cairo_image_surface_get_height(surface)),
              rotatedImageSize);
}

TEST(Image, testExtensionMetadataCloneAndSerializeRoundTrip) {
    static const std::vector<uint8_t> kPng = {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00,
            0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,
            0x0D, 0x0A, 0x2D, 0xB4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    const std::string pngBytes(reinterpret_cast<const char*>(kPng.data()), kPng.size());

    Image img;
    EXPECT_FALSE(img.hasExtensionMetadata());
    EXPECT_TRUE(img.getExtensionMetadata().empty());

    img.setImage(pngBytes);
    img.setTransformation({2.0, 0.0, 0.0, 2.0, {24.0, 36.0}});

    const std::string metaJson =
            R"({"extensionId":"sersif.physics-3d","modelId":"coord-spherical","params":{"r":2.0,"theta":48,"phi":40}})";
    img.setExtensionMetadata(metaJson);
    EXPECT_TRUE(img.hasExtensionMetadata());
    EXPECT_EQ(img.getExtensionMetadata(), metaJson);

    // clone() preserves extensionMetadata independently
    auto clonedBase = img.clone();
    auto* cloned = dynamic_cast<Image*>(clonedBase.get());
    ASSERT_NE(cloned, nullptr);
    EXPECT_TRUE(cloned->hasExtensionMetadata());
    EXPECT_EQ(cloned->getExtensionMetadata(), metaJson);

    cloned->setExtensionMetadata(R"({"extensionId":"sersif.physics-3d","modelId":"cube3d"})");
    EXPECT_EQ(img.getExtensionMetadata(), metaJson);

    // serialize() / readSerialized() preserves non-empty extensionMetadata
    auto roundTrip = [](const Image& src, Image& dst) {
        ObjectOutputStream out(new BinObjectEncoding);
        src.serialize(out);
        auto* raw = out.stealData();
        const std::string encoded(raw->str, raw->len);
        g_string_free(raw, TRUE);

        ObjectInputStream in;
        EXPECT_TRUE(in.read(encoded.data(), encoded.size()));
        dst.readSerialized(in);
    };

    Image restored;
    roundTrip(img, restored);
    EXPECT_TRUE(restored.hasExtensionMetadata());
    EXPECT_EQ(restored.getExtensionMetadata(), metaJson);
    EXPECT_EQ(restored.getBinaryData(), img.getBinaryData());

    // serialize() / readSerialized() preserves empty extensionMetadata
    img.setExtensionMetadata("");
    EXPECT_FALSE(img.hasExtensionMetadata());
    Image restoredEmpty;
    roundTrip(img, restoredEmpty);
    EXPECT_FALSE(restoredEmpty.hasExtensionMetadata());
    EXPECT_TRUE(restoredEmpty.getExtensionMetadata().empty());
}
