#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace jill {

// A small JSON reader, for the answers of GitHub (core/release.h).
struct JsonValue {
    enum class Type { kNull, kBool, kNumber, kString, kArray, kObject };
    Type type = Type::kNull;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<JsonValue> array;
    std::vector<std::pair<std::string, JsonValue>> object; // in the order of the text

    const JsonValue* get(std::string_view key) const; // nothing if absent, or if this is not an object
    double number_at(std::string_view key, double fallback) const;
    std::string string_at(std::string_view key, const std::string& fallback) const;
};

std::optional<JsonValue> parse_json(std::string_view text); // nothing if anything in the text is wrong

} // namespace jill
