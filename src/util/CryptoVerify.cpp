#include "util/CryptoVerify.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>

#include <glib.h>

namespace srb::crypto {

namespace {

using Fe = std::array<int64_t, 16>;

constexpr Fe FE_ZERO = {0};
constexpr Fe FE_ONE = {1};
// d = -121665 / 121666 mod (2^255 - 19)
constexpr Fe ED25519_D = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                          0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
// 2 * d mod p
constexpr Fe ED25519_D2 = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                           0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
// Base point B = (Bx, By)
constexpr Fe ED25519_BX = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                           0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr Fe ED25519_BY = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                           0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
// sqrt(-1) mod (2^255 - 19)
constexpr Fe ED25519_I = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                          0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

// Group order L = 2^252 + 27742317777372353535851937790883648493 (little-endian bytes)
constexpr std::array<uint8_t, 32> ED25519_L = {
        0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
};

void feCarry(Fe& o) noexcept {
    for (int i = 0; i < 16; ++i) {
        o[static_cast<size_t>(i)] += (1LL << 16);
        const int64_t c = o[static_cast<size_t>(i)] >> 16;
        o[static_cast<size_t>((i + 1) & 15)] += (c - 1) * (i == 15 ? 38 : 1);
        o[static_cast<size_t>(i)] -= c << 16;
    }
}

void feSwap(Fe& p, Fe& q, int b) noexcept {
    const int64_t mask = ~(static_cast<int64_t>(b) - 1);
    for (size_t i = 0; i < 16; ++i) {
        const int64_t t = mask & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

void feAdd(Fe& o, const Fe& a, const Fe& b) noexcept {
    for (size_t i = 0; i < 16; ++i) {
        o[i] = a[i] + b[i];
    }
}

void feSub(Fe& o, const Fe& a, const Fe& b) noexcept {
    for (size_t i = 0; i < 16; ++i) {
        o[i] = a[i] - b[i];
    }
}

void feMul(Fe& o, const Fe& a, const Fe& b) noexcept {
    int64_t t[31] = {};
    for (int i = 0; i < 16; ++i) {
        for (int j = 0; j < 16; ++j) {
            t[i + j] += a[static_cast<size_t>(i)] * b[static_cast<size_t>(j)];
        }
    }
    for (int i = 0; i < 15; ++i) {
        t[i] += 38 * t[i + 16];
    }
    for (size_t i = 0; i < 16; ++i) {
        o[i] = t[i];
    }
    feCarry(o);
    feCarry(o);
}

void feSq(Fe& o, const Fe& a) noexcept { feMul(o, a, a); }

void feInv(Fe& o, const Fe& i) noexcept {
    Fe c = i;
    for (int a = 253; a >= 0; --a) {
        feSq(c, c);
        if (a != 2 && a != 4) {
            feMul(c, c, i);
        }
    }
    o = c;
}

void fePow2523(Fe& o, const Fe& i) noexcept {
    Fe c = i;
    for (int a = 250; a >= 0; --a) {
        feSq(c, c);
        if (a != 1) {
            feMul(c, c, i);
        }
    }
    o = c;
}

void feUnpack(Fe& o, const uint8_t n[32]) noexcept {
    for (size_t i = 0; i < 16; ++i) {
        o[i] = static_cast<int64_t>(n[2 * i]) + (static_cast<int64_t>(n[2 * i + 1]) << 8);
    }
    o[15] &= 0x7fff;
}

void fePack(uint8_t o[32], const Fe& n) noexcept {
    Fe t = n;
    feCarry(t);
    feCarry(t);
    feCarry(t);
    Fe m{};
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (size_t i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        feSwap(t, m, 1 - b);
    }
    for (size_t i = 0; i < 16; ++i) {
        o[2 * i] = static_cast<uint8_t>(t[i] & 0xff);
        o[2 * i + 1] = static_cast<uint8_t>(t[i] >> 8);
    }
}

bool feEqual(const Fe& a, const Fe& b) noexcept {
    uint8_t sa[32];
    uint8_t sb[32];
    fePack(sa, a);
    fePack(sb, b);
    return constantTimeEqual(sa, sb);
}

int feParity(const Fe& a) noexcept {
    uint8_t d[32];
    fePack(d, a);
    return d[0] & 1;
}

struct PointExt {
    Fe x;
    Fe y;
    Fe z;
    Fe t;
};

void pointAdd(PointExt& p, const PointExt& q) noexcept {
    Fe a, b, c, d, t, e, f, g, h;
    feSub(a, p.y, p.x);
    feSub(t, q.y, q.x);
    feMul(a, a, t);
    feAdd(b, p.x, p.y);
    feAdd(t, q.x, q.y);
    feMul(b, b, t);
    feMul(c, p.t, q.t);
    feMul(c, c, ED25519_D2);
    feMul(d, p.z, q.z);
    feAdd(d, d, d);
    feSub(e, b, a);
    feSub(f, d, c);
    feAdd(g, d, c);
    feAdd(h, b, a);
    feMul(p.x, e, f);
    feMul(p.y, h, g);
    feMul(p.z, g, f);
    feMul(p.t, e, h);
}

void pointSwap(PointExt& p, PointExt& q, int b) noexcept {
    feSwap(p.x, q.x, b);
    feSwap(p.y, q.y, b);
    feSwap(p.z, q.z, b);
    feSwap(p.t, q.t, b);
}

void scalarMult(PointExt& out, const PointExt& base, const uint8_t scalar[32]) noexcept {
    out.x = FE_ZERO;
    out.y = FE_ONE;
    out.z = FE_ONE;
    out.t = FE_ZERO;
    PointExt q = base;
    for (int i = 255; i >= 0; --i) {
        const int bit = (scalar[i / 8] >> (i & 7)) & 1;
        pointSwap(out, q, bit);
        pointAdd(q, out);
        pointAdd(out, out);
        pointSwap(out, q, bit);
    }
}

void scalarMultBase(PointExt& out, const uint8_t scalar[32]) noexcept {
    PointExt base;
    base.x = ED25519_BX;
    base.y = ED25519_BY;
    base.z = FE_ONE;
    feMul(base.t, base.x, base.y);
    scalarMult(out, base, scalar);
}

void packPoint(uint8_t out[32], const PointExt& p) noexcept {
    Fe tx, ty, zi;
    feInv(zi, p.z);
    feMul(tx, p.x, zi);
    feMul(ty, p.y, zi);
    fePack(out, ty);
    out[31] ^= static_cast<uint8_t>(feParity(tx) << 7);
}

bool unpackNegPoint(PointExt& out, const uint8_t enc[32]) noexcept {
    // Reject non-canonical y >= p (2^255 - 19)
    // p in little-endian: ed ff ff ... ff 7f
    uint8_t yBytes[32];
    std::memcpy(yBytes, enc, 32);
    const int signBit = yBytes[31] >> 7;
    yBytes[31] &= 0x7f;

    static constexpr uint8_t P_BYTES[32] = {
            0xed, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f,
    };
    // Compare yBytes >= P_BYTES (most-significant byte first)
    bool geP = true;
    for (int i = 31; i >= 0; --i) {
        if (yBytes[i] < P_BYTES[i]) {
            geP = false;
            break;
        }
        if (yBytes[i] > P_BYTES[i]) {
            geP = true;
            break;
        }
    }
    if (geP) {
        return false;
    }

    out.z = FE_ONE;
    feUnpack(out.y, enc);

    Fe num, den, chk, t;
    feSq(num, out.y);
    feMul(den, num, ED25519_D);
    feSub(num, num, out.z);  // u = y^2 - 1
    feAdd(den, out.z, den);  // v = d*y^2 + 1

    // x = u * v^3 * (u * v^7)^((p-5)/8)
    feSq(t, den);
    feMul(t, t, den);      // v^3
    feMul(out.x, t, num);  // u * v^3
    feMul(t, t, t);        // v^6
    feMul(t, t, den);      // v^7
    feMul(t, t, num);      // u * v^7
    fePow2523(t, t);
    feMul(out.x, out.x, t);

    feSq(chk, out.x);
    feMul(chk, chk, den);
    if (!feEqual(chk, num)) {
        feMul(out.x, out.x, ED25519_I);
        feSq(chk, out.x);
        feMul(chk, chk, den);
        if (!feEqual(chk, num)) {
            return false;
        }
    }

    // RFC 8032 §5.1.3: if x == 0 and sign bit == 1, decoding fails
    if (feEqual(out.x, FE_ZERO) && signBit == 1) {
        return false;
    }

    // We want -A, so match parity to (1 - signBit) (equivalently negate x after matching signBit)
    if (feParity(out.x) == signBit) {
        feSub(out.x, FE_ZERO, out.x);
    }
    feMul(out.t, out.x, out.y);
    return true;
}

bool scalarLessThanL(const uint8_t s[32]) noexcept {
    for (int i = 31; i >= 0; --i) {
        if (s[i] < ED25519_L[static_cast<size_t>(i)]) {
            return true;
        }
        if (s[i] > ED25519_L[static_cast<size_t>(i)]) {
            return false;
        }
    }
    return false;  // equal to L is rejected
}

void reduceModL(uint8_t out[32], const uint8_t in[64]) noexcept {
    int64_t x[64];
    for (size_t i = 0; i < 64; ++i) {
        x[i] = static_cast<int64_t>(in[i]);
    }
    for (int i = 63; i >= 32; --i) {
        int64_t carry = 0;
        for (int j = i - 32; j < i - 12; ++j) {
            x[j] += carry - 16 * x[i] * static_cast<int64_t>(ED25519_L[static_cast<size_t>(j - (i - 32))]);
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    int64_t carry = 0;
    for (int j = 0; j < 32; ++j) {
        x[j] += carry - (x[31] >> 4) * static_cast<int64_t>(ED25519_L[static_cast<size_t>(j)]);
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; ++j) {
        x[j] -= carry * static_cast<int64_t>(ED25519_L[static_cast<size_t>(j)]);
    }
    for (int i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        out[i] = static_cast<uint8_t>(x[i] & 255);
    }
}

void sha512Multi(uint8_t digest[64], std::span<const uint8_t> part1, std::span<const uint8_t> part2,
                 std::span<const uint8_t> part3) noexcept {
    GChecksum* cs = g_checksum_new(G_CHECKSUM_SHA512);
    if (!part1.empty()) {
        g_checksum_update(cs, part1.data(), static_cast<gssize>(part1.size()));
    }
    if (!part2.empty()) {
        g_checksum_update(cs, part2.data(), static_cast<gssize>(part2.size()));
    }
    if (!part3.empty()) {
        g_checksum_update(cs, part3.data(), static_cast<gssize>(part3.size()));
    }
    gsize len = 64;
    g_checksum_get_digest(cs, digest, &len);
    g_checksum_free(cs);
}

}  // namespace

std::string sha256Hex(std::span<const uint8_t> data) {
    GChecksum* cs = g_checksum_new(G_CHECKSUM_SHA256);
    if (!data.empty()) {
        g_checksum_update(cs, data.data(), static_cast<gssize>(data.size()));
    }
    std::string hex = g_checksum_get_string(cs);
    g_checksum_free(cs);
    return hex;
}

std::string sha256Hex(std::string_view data) {
    return sha256Hex(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(data.data()), data.size()));
}

std::optional<std::string> sha256FileHex(const fs::path& filePath) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        return std::nullopt;
    }
    GChecksum* cs = g_checksum_new(G_CHECKSUM_SHA256);
    std::array<uint8_t, 65536> buf{};
    while (ifs.good()) {
        ifs.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        const auto got = ifs.gcount();
        if (got > 0) {
            g_checksum_update(cs, buf.data(), static_cast<gssize>(got));
        }
    }
    if (ifs.bad()) {
        g_checksum_free(cs);
        return std::nullopt;
    }
    std::string hex = g_checksum_get_string(cs);
    g_checksum_free(cs);
    return hex;
}

std::optional<std::vector<uint8_t>> decodeHex(std::string_view hex) {
    if (hex.size() % 2 != 0) {
        return std::nullopt;
    }
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        return -1;
    };
    for (size_t i = 0; i < hex.size(); i += 2) {
        const int hi = nibble(hex[i]);
        const int lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            return std::nullopt;
        }
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return out;
}

std::optional<std::vector<uint8_t>> decodeBase64(std::string_view b64) {
    // Strip ASCII whitespace only; reject invalid characters
    std::string clean;
    clean.reserve(b64.size());
    for (char c: b64) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            continue;
        }
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' ||
                        c == '/' || c == '=';
        if (!ok) {
            return std::nullopt;
        }
        clean.push_back(c);
    }
    if (clean.empty()) {
        return std::vector<uint8_t>{};
    }
    gsize outLen = 0;
    guchar* decoded = g_base64_decode(clean.c_str(), &outLen);
    if (!decoded) {
        return std::nullopt;
    }
    std::vector<uint8_t> result(decoded, decoded + outLen);
    g_free(decoded);
    return result;
}

std::string encodeBase64(std::span<const uint8_t> data) {
    if (data.empty()) {
        return {};
    }
    gchar* encoded = g_base64_encode(data.data(), data.size());
    if (!encoded) {
        return {};
    }
    std::string result(encoded);
    g_free(encoded);
    return result;
}

std::string encodeHex(std::span<const uint8_t> data) {
    static constexpr char HEX[] = "0123456789abcdef";
    std::string out;
    out.reserve(data.size() * 2);
    for (uint8_t b: data) {
        out.push_back(HEX[b >> 4U]);
        out.push_back(HEX[b & 0x0FU]);
    }
    return out;
}

bool constantTimeEqual(std::span<const uint8_t> a, std::span<const uint8_t> b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    uint8_t diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

bool verifyEd25519(const Ed25519PublicKey& publicKey, std::span<const uint8_t> message,
                   const Ed25519Signature& signature) noexcept {
    // 1. Reject non-canonical S >= L (prevents signature malleability)
    if (!scalarLessThanL(signature.data() + 32)) {
        return false;
    }

    // 2. Decode -A from public key
    PointExt negA;
    if (!unpackNegPoint(negA, publicKey.data())) {
        return false;
    }

    // 3. Compute h = SHA512(R || A || M) mod L
    uint8_t hDigest[64];
    sha512Multi(hDigest, std::span<const uint8_t>(signature.data(), 32), publicKey, message);
    uint8_t hReduced[32];
    reduceModL(hReduced, hDigest);

    // 4. Compute R' = [S]B + [h](-A)
    PointExt sB;
    PointExt hNegA;
    scalarMultBase(sB, signature.data() + 32);
    scalarMult(hNegA, negA, hReduced);
    pointAdd(sB, hNegA);

    uint8_t rCheck[32];
    packPoint(rCheck, sB);

    return constantTimeEqual(std::span<const uint8_t>(rCheck, 32), std::span<const uint8_t>(signature.data(), 32));
}

bool verifyEd25519Base64(std::string_view publicKeyBase64, std::string_view message, std::string_view signatureBase64) {
    const auto pkBytes = decodeBase64(publicKeyBase64);
    const auto sigBytes = decodeBase64(signatureBase64);
    if (!pkBytes || !sigBytes || pkBytes->size() != ED25519_PUBLIC_KEY_BYTES ||
        sigBytes->size() != ED25519_SIGNATURE_BYTES) {
        return false;
    }
    Ed25519PublicKey pk{};
    Ed25519Signature sig{};
    std::memcpy(pk.data(), pkBytes->data(), ED25519_PUBLIC_KEY_BYTES);
    std::memcpy(sig.data(), sigBytes->data(), ED25519_SIGNATURE_BYTES);
    return verifyEd25519(pk, std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(message.data()), message.size()),
                         sig);
}

std::string buildCanonicalSrbextPayload(std::string_view id, std::string_view version, std::string_view targetPlatform,
                                        std::string_view sha256HexLower, uint64_t sizeBytes) {
    std::string lowerSha(sha256HexLower);
    for (char& c: lowerSha) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::string out;
    out.reserve(32 + id.size() + version.size() + targetPlatform.size() + lowerSha.size());
    out += "srbext-v1\n";
    out += id;
    out.push_back('\n');
    out += version;
    out.push_back('\n');
    out += targetPlatform;
    out.push_back('\n');
    out += lowerSha;
    out.push_back('\n');
    out += std::to_string(sizeBytes);
    return out;
}

}  // namespace srb::crypto
