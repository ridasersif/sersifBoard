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

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <system_error>

#include <gtest/gtest.h>

#include "util/SrbPreviewExtractor.h"

#include "config-test.h"
#include "filesystem.h"


using namespace std;


TEST(UtilSrbPreviewExtractor, testNonExistingFile) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"THIS FILE DOES NOT EXIST.xoj"));

    EXPECT_EQ(PREVIEW_RESULT_COULD_NOT_OPEN_FILE, result);
}

TEST(UtilSrbPreviewExtractor, testExtensionCheck) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"test.xoi"));

    EXPECT_EQ(PREVIEW_RESULT_BAD_FILE_EXTENSION, result);
}

TEST(UtilSrbPreviewExtractor, testLoadGzipped) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"preview-test.xoj"));

    EXPECT_EQ(PREVIEW_RESULT_IMAGE_READ, result);

    gsize dataLen = 0;
    unsigned char* imageData = extractor.getData(dataLen);
    EXPECT_EQ(string("CppUnitTestString"), string((char*)imageData, (size_t)dataLen));
}

TEST(UtilSrbPreviewExtractor, testLoadGzipped2) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"preview-test2.xoj"));

    EXPECT_EQ(PREVIEW_RESULT_IMAGE_READ, result);

    gsize dataLen = 0;
    extractor.getData(dataLen);
    EXPECT_EQ((std::string::size_type)2856, dataLen);
}

TEST(UtilSrbPreviewExtractor, testLoad1Unzipped) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"preview-test.unzipped.xoj"));

    EXPECT_EQ(PREVIEW_RESULT_IMAGE_READ, result);

    gsize dataLen = 0;
    unsigned char* imageData = extractor.getData(dataLen);
    EXPECT_EQ(string("CppUnitTestString"), string((char*)imageData, (size_t)dataLen));
}

TEST(UtilSrbPreviewExtractor, testLoad1Zipped) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"packaged_xopp/testPreview.xopp"));

    EXPECT_EQ(PREVIEW_RESULT_IMAGE_READ, result);

    gsize dataLen = 0;
    unsigned char* imageData = extractor.getData(dataLen);
    EXPECT_EQ(string("CppUnitTestString \n"), string((char*)imageData, (size_t)dataLen));
}

TEST(UtilSrbPreviewExtractor, testLoad2Zipped) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"packaged_xopp/testPreview2.xopp"));

    EXPECT_EQ(PREVIEW_RESULT_IMAGE_READ, result);

    gsize dataLen = 0;
    extractor.getData(dataLen);
    EXPECT_EQ((std::string::size_type)804, dataLen);
}

TEST(UtilSrbPreviewExtractor, testNoPreview) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"preview-test-no-preview.unzipped.xoj"));

    EXPECT_EQ(PREVIEW_RESULT_NO_PREVIEW, result);
}

TEST(UtilSrbPreviewExtractor, testInvalidFile) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"preview-test-invalid.xoj"));

    EXPECT_EQ(PREVIEW_RESULT_ERROR_READING_PREVIEW, result);
}

TEST(UtilSrbPreviewExtractor, testNonExistingSrbFile) {
    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(GET_TESTFILE(u8"THIS FILE DOES NOT EXIST.srb"));

    EXPECT_EQ(PREVIEW_RESULT_COULD_NOT_OPEN_FILE, result);
}

TEST(UtilSrbPreviewExtractor, testLoadSrb) {
    const fs::path tmpSrb = fs::temp_directory_path() / "sersifboard-preview-test.srb";
    {
        std::ofstream ofs(tmpSrb, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(ofs.is_open());
        ofs << "<?xml version=\"1.0\" standalone=\"no\"?>\n"
               "<sersifboard creator=\"Sersif Board\" fileversion=\"4\">\n"
               "<title>Sersif Board document</title>\n"
               "<preview>Q3BwVW5pdFRlc3RTdHJpbmc=</preview>\n"
               "<page width=\"595.28\" height=\"841.89\">\n"
               "<background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>\n"
               "<layer/>\n"
               "</page>\n"
               "</sersifboard>\n";
    }

    SrbPreviewExtractor extractor;
    PreviewExtractResult result = extractor.readFile(tmpSrb);

    std::error_code ec;
    fs::remove(tmpSrb, ec);

    EXPECT_EQ(PREVIEW_RESULT_IMAGE_READ, result);

    gsize dataLen = 0;
    unsigned char* imageData = extractor.getData(dataLen);
    EXPECT_EQ(string("CppUnitTestString"), string((char*)imageData, (size_t)dataLen));
}
