/*
 * Sersif Board
 *
 * Phase 0 unit tests: JsonValue, CryptoVerify (SHA-256 & RFC 8032 Ed25519),
 * ZipArchiveExtractor (Zip Slip, symlinks, zip bombs), and HttpClient streaming.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include <atomic>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <zip.h>

#include "util/CryptoVerify.h"
#include "util/HttpClient.h"
#include "util/JsonValue.h"
#include "util/ZipArchiveExtractor.h"

#include "filesystem.h"

namespace {

struct TempDirGuard {
    fs::path dir;
    explicit TempDirGuard(const std::string& name): dir(fs::temp_directory_path() / name) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

bool createTestZip(const fs::path& zipPath,
                   const std::vector<std::tuple<std::string, std::string, bool>>& entries) {
    int err = 0;
    const auto u8 = zipPath.u8string();
    const std::string pathStr(reinterpret_cast<const char*>(u8.data()), u8.size());
    zip_t* z = zip_open(pathStr.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &err);
    if (!z) {
        return false;
    }
    for (const auto& [name, content, asSymlink]: entries) {
        char* copy = static_cast<char*>(std::malloc(content.size() ? content.size() : 1));
        if (!copy) {
            zip_discard(z);
            return false;
        }
        if (!content.empty()) {
            std::memcpy(copy, content.data(), content.size());
        }
        zip_source_t* src = zip_source_buffer(z, copy, content.size(), 1);
        if (!src) {
            std::free(copy);
            zip_discard(z);
            return false;
        }
        const zip_int64_t idx = zip_file_add(z, name.c_str(), src, ZIP_FL_ENC_UTF_8);
        if (idx < 0) {
            zip_source_free(src);
            zip_discard(z);
            return false;
        }
        if (asSymlink) {
            // Unix symlink external attribute: S_IFLNK (0120000) | 0777 shifted by 16
            const zip_uint32_t extAttr = (0120777U << 16U);
            zip_file_set_external_attributes(z, static_cast<zip_uint64_t>(idx), 0, ZIP_OPSYS_UNIX, extAttr);
        }
    }
    return zip_close(z) == 0;
}

std::string toFileUrl(const fs::path& p) {
    std::string s = p.generic_string();
    if (!s.empty() && s.front() != '/') {
        return "file:///" + s;
    }
    return "file://" + s;
}

}  // namespace

TEST(ExtensionInfraUtilTest, JsonValueParseSerializeAndEdgeCases) {
    const std::string raw = R"json({
        "id": "sersif.math3d",
        "title": {"ar": "الرياضيات ثلاثية الأبعاد", "en": "Math 3D \uD83D\uDE80"},
        "version": 1,
        "ratio": 3.14159,
        "enabled": true,
        "extra": null,
        "items": [1, "two", false, {"nested": -42}]
    })json";

    const auto parsed = srb::json::parse(raw);
    ASSERT_TRUE(parsed.ok()) << parsed.error;
    const auto& root = *parsed.value;
    EXPECT_EQ(root.getString("id"), "sersif.math3d");
    EXPECT_EQ(root.getInt("version"), 1);
    EXPECT_NEAR(root.getDouble("ratio"), 3.14159, 1e-6);
    EXPECT_TRUE(root.getBool("enabled"));
    ASSERT_NE(root.find("extra"), nullptr);
    EXPECT_TRUE(root.find("extra")->isNull());

    const auto* title = root.find("title");
    ASSERT_NE(title, nullptr);
    EXPECT_EQ(title->getString("ar"), "الرياضيات ثلاثية الأبعاد");
    EXPECT_EQ(title->getString("en"), "Math 3D \xF0\x9F\x9A\x80");

    // Round-trip dump -> parse
    const auto reparsed = srb::json::parse(root.dump(2));
    ASSERT_TRUE(reparsed.ok()) << reparsed.error;
    EXPECT_EQ(*reparsed.value, root);

    // Reject deep nesting & trailing garbage
    std::string deep(80, '[');
    deep += std::string(80, ']');
    EXPECT_FALSE(srb::json::parse(deep, 64).ok());
    EXPECT_FALSE(srb::json::parse("{\"a\":1} trailing").ok());
}

TEST(ExtensionInfraUtilTest, CryptoVerifySha256AndRfc8032Ed25519Vectors) {
    // 1. Standard SHA-256 vectors
    EXPECT_EQ(srb::crypto::sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(srb::crypto::sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    // 2. RFC 8032 Section 7.1 Test Vector 1 (empty message)
    {
        const auto pkVec = srb::crypto::decodeHex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        const auto sigVec = srb::crypto::decodeHex(
                "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
                "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        ASSERT_TRUE(pkVec && sigVec);
        srb::crypto::Ed25519PublicKey pk{};
        srb::crypto::Ed25519Signature sig{};
        std::memcpy(pk.data(), pkVec->data(), 32);
        std::memcpy(sig.data(), sigVec->data(), 64);

        EXPECT_TRUE(srb::crypto::verifyEd25519(pk, {}, sig));

        // 1-bit tamper in signature must fail
        auto badSig = sig;
        badSig[10] ^= 0x01;
        EXPECT_FALSE(srb::crypto::verifyEd25519(pk, {}, badSig));

        // Non-empty message with empty-message signature must fail
        const uint8_t msg[1] = {0x00};
        EXPECT_FALSE(srb::crypto::verifyEd25519(pk, msg, sig));

        // Base64 helper round-trip
        EXPECT_TRUE(srb::crypto::verifyEd25519Base64(srb::crypto::encodeBase64(pk), "", srb::crypto::encodeBase64(sig)));
    }

    // 3. RFC 8032 Section 7.1 Test Vector 2 (1-byte message 0x72)
    {
        const auto pkVec = srb::crypto::decodeHex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
        const auto msgVec = srb::crypto::decodeHex("72");
        const auto sigVec = srb::crypto::decodeHex(
                "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
                "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");
        ASSERT_TRUE(pkVec && msgVec && sigVec);
        srb::crypto::Ed25519PublicKey pk{};
        srb::crypto::Ed25519Signature sig{};
        std::memcpy(pk.data(), pkVec->data(), 32);
        std::memcpy(sig.data(), sigVec->data(), 64);
        EXPECT_TRUE(srb::crypto::verifyEd25519(pk, *msgVec, sig));

        // Reject non-canonical S >= L (set top bit of S)
        auto malleableSig = sig;
        malleableSig[63] |= 0x10;
        EXPECT_FALSE(srb::crypto::verifyEd25519(pk, *msgVec, malleableSig));
    }

    // 4. RFC 8032 Section 7.1 Test Vector 3 (2-byte message 0xaf82)
    {
        const auto pkVec = srb::crypto::decodeHex("fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025");
        const auto msgVec = srb::crypto::decodeHex("af82");
        const auto sigVec = srb::crypto::decodeHex(
                "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
                "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a");
        ASSERT_TRUE(pkVec && msgVec && sigVec);
        srb::crypto::Ed25519PublicKey pk{};
        srb::crypto::Ed25519Signature sig{};
        std::memcpy(pk.data(), pkVec->data(), 32);
        std::memcpy(sig.data(), sigVec->data(), 64);
        EXPECT_TRUE(srb::crypto::verifyEd25519(pk, *msgVec, sig));
    }

    // 5. Canonical payload format
    EXPECT_EQ(srb::crypto::buildCanonicalSrbextPayload("sersif.demo", "1.0.0", "universal", "AABBCC", 4096),
              "srbext-v1\nsersif.demo\n1.0.0\nuniversal\naabbcc\n4096");
}

TEST(ExtensionInfraUtilTest, ZipArchiveExtractorValidatesSecurityAndExtracts) {
    TempDirGuard tmp("sersif_zip_extractor_test");

    // Path validator unit checks
    EXPECT_TRUE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("extension.json"));
    EXPECT_TRUE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("icons/cube.svg"));
    EXPECT_FALSE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("../evil.txt"));
    EXPECT_FALSE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("icons/../../evil.txt"));
    EXPECT_FALSE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("/etc/passwd"));
    EXPECT_FALSE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("\\Windows\\System32\\x.dll"));
    EXPECT_FALSE(srb::util::ZipArchiveExtractor::isSafeRelativeEntryPath("C:/evil.txt"));

    // 1. Valid archive extraction & single entry read
    const fs::path validZip = tmp.dir / "valid.srbext";
    ASSERT_TRUE(createTestZip(validZip, {{"extension.json", "{\"id\":\"sersif.ok\"}", false},
                                         {"icons/test.svg", "<svg/>", false}}));

    const auto manifestText = srb::util::ZipArchiveExtractor::readEntryText(validZip, "extension.json");
    ASSERT_TRUE(manifestText.has_value());
    EXPECT_EQ(*manifestText, "{\"id\":\"sersif.ok\"}");

    const fs::path outDir = tmp.dir / "extracted";
    const auto res = srb::util::ZipArchiveExtractor::extractToDirectory(validZip, outDir);
    ASSERT_TRUE(res.ok) << res.errorMessage;
    EXPECT_EQ(res.extractedFiles, 2U);
    EXPECT_TRUE(fs::exists(outDir / "extension.json"));
    EXPECT_TRUE(fs::exists(outDir / "icons" / "test.svg"));

    // 2. Zip-Slip archive must be rejected
    const fs::path slipZip = tmp.dir / "slip.srbext";
    ASSERT_TRUE(createTestZip(slipZip, {{"../escaped.txt", "pwned", false}}));
    const auto slipRes = srb::util::ZipArchiveExtractor::extractToDirectory(slipZip, tmp.dir / "slip_out");
    EXPECT_FALSE(slipRes.ok);
    EXPECT_FALSE(fs::exists(tmp.dir / "escaped.txt"));

    // 3. Symlink entry must be rejected
    const fs::path symZip = tmp.dir / "sym.srbext";
    ASSERT_TRUE(createTestZip(symZip, {{"link.txt", "/etc/passwd", true}}));
    const auto symRes = srb::util::ZipArchiveExtractor::extractToDirectory(symZip, tmp.dir / "sym_out");
    EXPECT_FALSE(symRes.ok);

    // 4. Size-limit (zip bomb) protection
    const fs::path bigZip = tmp.dir / "big.srbext";
    ASSERT_TRUE(createTestZip(bigZip, {{"big.bin", std::string(4096, 'A'), false}}));
    srb::util::ZipExtractOptions tinyLimit;
    tinyLimit.maxTotalUnpackedBytes = 1024;
    EXPECT_FALSE(srb::util::ZipArchiveExtractor::extractToDirectory(bigZip, tmp.dir / "big_out", tinyLimit).ok);
}

TEST(ExtensionInfraUtilTest, HttpClientLocalFileStreamHashAndCancel) {
    TempDirGuard tmp("sersif_http_client_test");
    const fs::path srcFile = tmp.dir / "catalog.json";
    const std::string payload = "{\"schemaVersion\":1,\"extensions\":[]}";
    {
        std::ofstream ofs(srcFile, std::ios::binary);
        ofs << payload;
    }

    const std::string url = toFileUrl(srcFile);

    // File URLs blocked unless explicitly allowed
    EXPECT_FALSE(srb::net::HttpClient::getString(url).ok);

    srb::net::HttpRequestOptions opts;
    opts.allowFileUrl = true;
    const auto strRes = srb::net::HttpClient::getString(url, opts);
    ASSERT_TRUE(strRes.ok) << strRes.errorMessage;
    EXPECT_EQ(strRes.body, payload);

    // Streaming download with progress + SHA-256
    uint64_t lastProgress = 0;
    opts.onProgress = [&](uint64_t dl, uint64_t) { lastProgress = dl; };
    const fs::path dstFile = tmp.dir / "downloaded.json";
    const auto dlRes = srb::net::HttpClient::downloadToFile(url, dstFile, opts);
    ASSERT_TRUE(dlRes.ok) << dlRes.errorMessage;
    EXPECT_EQ(dlRes.bytesWritten, payload.size());
    EXPECT_EQ(lastProgress, payload.size());
    EXPECT_EQ(dlRes.sha256Hex, srb::crypto::sha256Hex(payload));

    // Pre-canceled token aborts cleanly
    std::atomic<bool> cancel{true};
    opts.cancelToken = &cancel;
    const auto cancelRes = srb::net::HttpClient::downloadToFile(url, tmp.dir / "canceled.json", opts);
    EXPECT_FALSE(cancelRes.ok);
    EXPECT_TRUE(cancelRes.canceled);
}
