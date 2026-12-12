/*
 * Sersif Board
 *
 * Cryptographic verification utilities: SHA-256 (GLib GChecksum) and RFC 8032 Ed25519
 * signature verification (zero external dependencies).
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "filesystem.h"

namespace srb::crypto {

constexpr size_t ED25519_PUBLIC_KEY_BYTES = 32;
constexpr size_t ED25519_SIGNATURE_BYTES = 64;
constexpr size_t SHA256_BYTES = 32;

using Ed25519PublicKey = std::array<uint8_t, ED25519_PUBLIC_KEY_BYTES>;
using Ed25519Signature = std::array<uint8_t, ED25519_SIGNATURE_BYTES>;

/**
 * Compute lowercase hexadecimal SHA-256 digest of a byte span.
 */
[[nodiscard]] std::string sha256Hex(std::span<const uint8_t> data);
[[nodiscard]] std::string sha256Hex(std::string_view data);

/**
 * Compute lowercase hexadecimal SHA-256 digest of a file via streaming reads.
 */
[[nodiscard]] std::optional<std::string> sha256FileHex(const fs::path& filePath);

/**
 * Hex / Base64 decoding helpers.
 */
[[nodiscard]] std::optional<std::vector<uint8_t>> decodeHex(std::string_view hex);
[[nodiscard]] std::optional<std::vector<uint8_t>> decodeBase64(std::string_view b64);
[[nodiscard]] std::string encodeBase64(std::span<const uint8_t> data);
[[nodiscard]] std::string encodeHex(std::span<const uint8_t> data);

/**
 * Constant-time comparison of two byte spans of equal length.
 */
[[nodiscard]] bool constantTimeEqual(std::span<const uint8_t> a, std::span<const uint8_t> b) noexcept;

/**
 * Verify an RFC 8032 Ed25519 detached signature over `message`.
 * Enforces canonical scalar S < L and canonical curve point encoding.
 */
[[nodiscard]] bool verifyEd25519(const Ed25519PublicKey& publicKey, std::span<const uint8_t> message,
                                 const Ed25519Signature& signature) noexcept;

[[nodiscard]] bool verifyEd25519Base64(std::string_view publicKeyBase64, std::string_view message,
                                       std::string_view signatureBase64);

/**
 * Build canonical signed payload for `.srbext` marketplace verification:
 *   "srbext-v1\n" + id + "\n" + version + "\n" + targetPlatform + "\n" + sha256_lower + "\n" + sizeBytes
 */
[[nodiscard]] std::string buildCanonicalSrbextPayload(std::string_view id, std::string_view version,
                                                      std::string_view targetPlatform, std::string_view sha256HexLower,
                                                      uint64_t sizeBytes);

}  // namespace srb::crypto
