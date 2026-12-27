#pragma once

#include <cstdint>

namespace jill {

// A 16-bit signed variable of the original program: every store wraps, every read is an int.
class Word {
public:
    constexpr Word() = default;
    constexpr Word(int value) : value_(static_cast<std::int16_t>(value)) {}
    constexpr operator int() const { return value_; }

    constexpr Word& operator+=(int other) { return *this = value_ + other; }
    constexpr Word& operator-=(int other) { return *this = value_ - other; }
    constexpr Word& operator^=(int other) { return *this = value_ ^ other; }
    constexpr Word& operator++() { return *this += 1; }
    constexpr Word& operator--() { return *this -= 1; }

private:
    std::int16_t value_ = 0;
};

} // namespace jill
