#include "util/JsonValue.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>

#include <glib.h>

namespace srb::json {

namespace {

void appendUtf8(uint32_t cp, std::string& out) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (cp >> 6U)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (cp >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | (cp >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
}

class Parser {
public:
    Parser(std::string_view src, int maxDepth): input(src), maxDepth(maxDepth) {}

    ParseResult run() {
        ParseResult res;
        skipWs();
        if (pos >= input.size()) {
            res.error = "Empty JSON input";
            return res;
        }
        auto val = parseValue(0);
        if (!val) {
            res.error = error.empty() ? "Invalid JSON syntax" : error;
            return res;
        }
        skipWs();
        if (pos != input.size()) {
            res.error = "Trailing characters after JSON value";
            return res;
        }
        res.value = std::move(*val);
        return res;
    }

private:
    void skipWs() {
        while (pos < input.size()) {
            const char c = input[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos;
            } else {
                break;
            }
        }
    }

    bool parseHex4(uint32_t& out) {
        if (pos + 4 > input.size()) {
            return false;
        }
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input[pos++];
            v <<= 4U;
            if (c >= '0' && c <= '9') {
                v |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                v |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return false;
            }
        }
        out = v;
        return true;
    }

    std::optional<std::string> parseString() {
        skipWs();
        if (pos >= input.size() || input[pos] != '"') {
            error = "Expected string";
            return std::nullopt;
        }
        ++pos;
        std::string out;
        while (pos < input.size()) {
            const char c = input[pos++];
            if (c == '"') {
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20U) {
                error = "Unescaped control character in string";
                return std::nullopt;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos >= input.size()) {
                error = "Unterminated escape sequence";
                return std::nullopt;
            }
            const char esc = input[pos++];
            switch (esc) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parseHex4(cp)) {
                        error = "Invalid \\u escape";
                        return std::nullopt;
                    }
                    if (cp >= 0xD800U && cp <= 0xDBFFU) {
                        if (pos + 6 <= input.size() && input[pos] == '\\' && input[pos + 1] == 'u') {
                            pos += 2;
                            uint32_t low = 0;
                            if (!parseHex4(low) || low < 0xDC00U || low > 0xDFFFU) {
                                error = "Invalid UTF-16 low surrogate";
                                return std::nullopt;
                            }
                            cp = 0x10000U + (((cp - 0xD800U) << 10U) | (low - 0xDC00U));
                        } else {
                            error = "Missing UTF-16 low surrogate";
                            return std::nullopt;
                        }
                    } else if (cp >= 0xDC00U && cp <= 0xDFFFU) {
                        error = "Unexpected UTF-16 low surrogate";
                        return std::nullopt;
                    }
                    appendUtf8(cp, out);
                    break;
                }
                default:
                    error = "Unknown escape sequence";
                    return std::nullopt;
            }
        }
        error = "Unterminated string";
        return std::nullopt;
    }

    std::optional<JsonValue> parseNumber() {
        const size_t start = pos;
        if (pos < input.size() && input[pos] == '-') {
            ++pos;
        }
        if (pos >= input.size()) {
            error = "Invalid number";
            return std::nullopt;
        }
        if (input[pos] == '0') {
            ++pos;
        } else if (input[pos] >= '1' && input[pos] <= '9') {
            while (pos < input.size() && input[pos] >= '0' && input[pos] <= '9') {
                ++pos;
            }
        } else {
            error = "Invalid number digit";
            return std::nullopt;
        }

        bool isFloat = false;
        if (pos < input.size() && input[pos] == '.') {
            isFloat = true;
            ++pos;
            if (pos >= input.size() || input[pos] < '0' || input[pos] > '9') {
                error = "Invalid fractional number";
                return std::nullopt;
            }
            while (pos < input.size() && input[pos] >= '0' && input[pos] <= '9') {
                ++pos;
            }
        }
        if (pos < input.size() && (input[pos] == 'e' || input[pos] == 'E')) {
            isFloat = true;
            ++pos;
            if (pos < input.size() && (input[pos] == '+' || input[pos] == '-')) {
                ++pos;
            }
            if (pos >= input.size() || input[pos] < '0' || input[pos] > '9') {
                error = "Invalid exponent";
                return std::nullopt;
            }
            while (pos < input.size() && input[pos] >= '0' && input[pos] <= '9') {
                ++pos;
            }
        }

        const std::string_view token = input.substr(start, pos - start);
        if (!isFloat) {
            int64_t intVal = 0;
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), intVal);
            if (ec == std::errc{} && ptr == token.data() + token.size()) {
                return JsonValue(intVal);
            }
        }
        // Fallback to locale-independent ASCII double (handles huge integers or floats under any LC_NUMERIC)
        std::string tmp(token);
        char* endPtr = nullptr;
        const double dVal = g_ascii_strtod(tmp.c_str(), &endPtr);
        if (endPtr != tmp.c_str() + tmp.size() || !std::isfinite(dVal)) {
            error = "Number out of range";
            return std::nullopt;
        }
        return JsonValue(dVal);
    }

    std::optional<JsonValue> parseValue(int depth) {
        if (depth > maxDepth) {
            error = "JSON nesting depth exceeded";
            return std::nullopt;
        }
        skipWs();
        if (pos >= input.size()) {
            error = "Unexpected end of JSON";
            return std::nullopt;
        }
        const char c = input[pos];
        if (c == '"') {
            auto s = parseString();
            if (!s) {
                return std::nullopt;
            }
            return JsonValue(std::move(*s));
        }
        if (c == '{') {
            ++pos;
            JsonValue::Object obj;
            skipWs();
            if (pos < input.size() && input[pos] == '}') {
                ++pos;
                return JsonValue(std::move(obj));
            }
            while (true) {
                auto key = parseString();
                if (!key) {
                    return std::nullopt;
                }
                skipWs();
                if (pos >= input.size() || input[pos] != ':') {
                    error = "Expected ':' in object";
                    return std::nullopt;
                }
                ++pos;
                auto val = parseValue(depth + 1);
                if (!val) {
                    return std::nullopt;
                }
                obj.insert_or_assign(std::move(*key), std::move(*val));
                skipWs();
                if (pos < input.size() && input[pos] == ',') {
                    ++pos;
                    continue;
                }
                if (pos < input.size() && input[pos] == '}') {
                    ++pos;
                    return JsonValue(std::move(obj));
                }
                error = "Expected ',' or '}' in object";
                return std::nullopt;
            }
        }
        if (c == '[') {
            ++pos;
            JsonValue::Array arr;
            skipWs();
            if (pos < input.size() && input[pos] == ']') {
                ++pos;
                return JsonValue(std::move(arr));
            }
            while (true) {
                auto val = parseValue(depth + 1);
                if (!val) {
                    return std::nullopt;
                }
                arr.push_back(std::move(*val));
                skipWs();
                if (pos < input.size() && input[pos] == ',') {
                    ++pos;
                    continue;
                }
                if (pos < input.size() && input[pos] == ']') {
                    ++pos;
                    return JsonValue(std::move(arr));
                }
                error = "Expected ',' or ']' in array";
                return std::nullopt;
            }
        }
        if (c == 't' && input.substr(pos, 4) == "true") {
            pos += 4;
            return JsonValue(true);
        }
        if (c == 'f' && input.substr(pos, 5) == "false") {
            pos += 5;
            return JsonValue(false);
        }
        if (c == 'n' && input.substr(pos, 4) == "null") {
            pos += 4;
            return JsonValue(nullptr);
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parseNumber();
        }
        error = "Unexpected token in JSON";
        return std::nullopt;
    }

    std::string_view input;
    size_t pos = 0;
    int maxDepth = 64;
    std::string error;
};

void dumpString(std::string_view s, std::string& out) {
    out.push_back('"');
    for (unsigned char ch: s) {
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (ch < 0x20U) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(ch));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}

void dumpValue(const JsonValue& val, int indent, int level, std::string& out) {
    switch (val.type()) {
        case JsonValue::Type::Null:
            out += "null";
            break;
        case JsonValue::Type::Bool:
            out += val.asBool() ? "true" : "false";
            break;
        case JsonValue::Type::Int:
            out += std::to_string(val.asInt());
            break;
        case JsonValue::Type::Double: {
            const double d = val.asDouble();
            if (!std::isfinite(d)) {
                out += "null";
            } else {
                char buf[G_ASCII_DTOSTR_BUF_SIZE];
                g_ascii_formatd(buf, sizeof(buf), "%.17g", d);
                out += buf;
            }
            break;
        }
        case JsonValue::Type::String:
            dumpString(val.asString(), out);
            break;
        case JsonValue::Type::Array: {
            const auto& arr = val.asArray();
            if (arr.empty()) {
                out += "[]";
                break;
            }
            out.push_back('[');
            for (size_t i = 0; i < arr.size(); ++i) {
                if (i > 0) {
                    out.push_back(',');
                }
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((level + 1) * indent), ' ');
                }
                dumpValue(arr[i], indent, level + 1, out);
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>(level * indent), ' ');
            }
            out.push_back(']');
            break;
        }
        case JsonValue::Type::Object: {
            const auto& obj = val.asObject();
            if (obj.empty()) {
                out += "{}";
                break;
            }
            out.push_back('{');
            bool first = true;
            for (const auto& [k, v]: obj) {
                if (!first) {
                    out.push_back(',');
                }
                first = false;
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((level + 1) * indent), ' ');
                }
                dumpString(k, out);
                out += (indent >= 0 ? ": " : ":");
                dumpValue(v, indent, level + 1, out);
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>(level * indent), ' ');
            }
            out.push_back('}');
            break;
        }
    }
}

}  // namespace

std::string JsonValue::dump(int indent) const {
    std::string out;
    dumpValue(*this, indent, 0, out);
    return out;
}

ParseResult parse(std::string_view input, int maxDepth) {
    Parser parser(input, maxDepth);
    return parser.run();
}

}  // namespace srb::json
