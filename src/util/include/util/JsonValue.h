/*
 * Sersif Board
 *
 * Lightweight RFC-8259 JSON DOM value, parser, and serializer (zero external deps).
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace srb::json {

class JsonValue {
public:
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue, std::less<>>;

    enum class Type : uint8_t {
        Null = 0,
        Bool,
        Int,
        Double,
        String,
        Array,
        Object,
    };

    JsonValue() noexcept: data(std::monostate{}) {}
    JsonValue(std::nullptr_t) noexcept: data(std::monostate{}) {}
    JsonValue(bool b) noexcept: data(b) {}
    JsonValue(int i) noexcept: data(static_cast<int64_t>(i)) {}
    JsonValue(int64_t i) noexcept: data(i) {}
    JsonValue(size_t u) noexcept: data(static_cast<int64_t>(u)) {}
    JsonValue(double d) noexcept: data(d) {}
    JsonValue(const char* s): data(std::string(s ? s : "")) {}
    JsonValue(std::string_view s): data(std::string(s)) {}
    JsonValue(std::string s) noexcept: data(std::move(s)) {}
    JsonValue(Array arr) noexcept: data(std::move(arr)) {}
    JsonValue(Object obj) noexcept: data(std::move(obj)) {}

    [[nodiscard]] static JsonValue object() { return JsonValue(Object{}); }
    [[nodiscard]] static JsonValue array() { return JsonValue(Array{}); }

    [[nodiscard]] Type type() const noexcept { return static_cast<Type>(this->data.index()); }
    [[nodiscard]] bool isNull() const noexcept { return std::holds_alternative<std::monostate>(this->data); }
    [[nodiscard]] bool isBool() const noexcept { return std::holds_alternative<bool>(this->data); }
    [[nodiscard]] bool isInt() const noexcept { return std::holds_alternative<int64_t>(this->data); }
    [[nodiscard]] bool isDouble() const noexcept { return std::holds_alternative<double>(this->data); }
    [[nodiscard]] bool isNumber() const noexcept { return isInt() || isDouble(); }
    [[nodiscard]] bool isString() const noexcept { return std::holds_alternative<std::string>(this->data); }
    [[nodiscard]] bool isArray() const noexcept { return std::holds_alternative<Array>(this->data); }
    [[nodiscard]] bool isObject() const noexcept { return std::holds_alternative<Object>(this->data); }

    [[nodiscard]] bool asBool(bool fallback = false) const noexcept {
        return isBool() ? std::get<bool>(this->data) : fallback;
    }
    [[nodiscard]] int64_t asInt(int64_t fallback = 0) const noexcept {
        if (isInt()) {
            return std::get<int64_t>(this->data);
        }
        if (isDouble()) {
            return static_cast<int64_t>(std::get<double>(this->data));
        }
        return fallback;
    }
    [[nodiscard]] double asDouble(double fallback = 0.0) const noexcept {
        if (isDouble()) {
            return std::get<double>(this->data);
        }
        if (isInt()) {
            return static_cast<double>(std::get<int64_t>(this->data));
        }
        return fallback;
    }
    [[nodiscard]] const std::string& asString() const noexcept {
        static const std::string empty;
        return isString() ? std::get<std::string>(this->data) : empty;
    }
    [[nodiscard]] const Array& asArray() const noexcept {
        static const Array empty;
        return isArray() ? std::get<Array>(this->data) : empty;
    }
    [[nodiscard]] Array& asArrayMut() {
        if (!isArray()) {
            this->data = Array{};
        }
        return std::get<Array>(this->data);
    }
    [[nodiscard]] const Object& asObject() const noexcept {
        static const Object empty;
        return isObject() ? std::get<Object>(this->data) : empty;
    }
    [[nodiscard]] Object& asObjectMut() {
        if (!isObject()) {
            this->data = Object{};
        }
        return std::get<Object>(this->data);
    }

    [[nodiscard]] bool contains(std::string_view key) const noexcept {
        if (!isObject()) {
            return false;
        }
        const auto& obj = std::get<Object>(this->data);
        return obj.find(key) != obj.end();
    }

    [[nodiscard]] const JsonValue* find(std::string_view key) const noexcept {
        if (!isObject()) {
            return nullptr;
        }
        const auto& obj = std::get<Object>(this->data);
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }

    JsonValue& operator[](const std::string& key) { return asObjectMut()[key]; }
    void pushBack(JsonValue val) { asArrayMut().push_back(std::move(val)); }

    [[nodiscard]] std::string getString(std::string_view key, std::string fallback = {}) const {
        if (const auto* v = find(key); v && v->isString()) {
            return v->asString();
        }
        return fallback;
    }
    [[nodiscard]] int64_t getInt(std::string_view key, int64_t fallback = 0) const noexcept {
        if (const auto* v = find(key); v && v->isNumber()) {
            return v->asInt(fallback);
        }
        return fallback;
    }
    [[nodiscard]] double getDouble(std::string_view key, double fallback = 0.0) const noexcept {
        if (const auto* v = find(key); v && v->isNumber()) {
            return v->asDouble(fallback);
        }
        return fallback;
    }
    [[nodiscard]] bool getBool(std::string_view key, bool fallback = false) const noexcept {
        if (const auto* v = find(key); v && v->isBool()) {
            return v->asBool(fallback);
        }
        return fallback;
    }

    [[nodiscard]] std::string dump(int indent = -1) const;

    [[nodiscard]] bool operator==(const JsonValue& other) const = default;

private:
    std::variant<std::monostate, bool, int64_t, double, std::string, Array, Object> data;
};

struct ParseResult {
    std::optional<JsonValue> value;
    std::string error;

    [[nodiscard]] bool ok() const noexcept { return value.has_value(); }
};

[[nodiscard]] ParseResult parse(std::string_view input, int maxDepth = 64);

}  // namespace srb::json
