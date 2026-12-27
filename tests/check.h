#pragma once

#include <cstdlib>
#include <exception>
#include <iostream>

inline void check(bool condition, const char* file, int line) {
    if (!condition) {
        std::cerr << file << ':' << line << ": check failed\n";
        std::exit(1);
    }
}

template <typename Function>
void check_throws(Function&& function, const char* file, int line) {
    try {
        function();
    } catch (const std::exception&) {
        return;
    }
    std::cerr << file << ':' << line << ": expected an exception\n";
    std::exit(1);
}

#define CHECK(expression) check((expression), __FILE__, __LINE__)
#define CHECK_THROWS(expression) check_throws([&] { static_cast<void>(expression); }, __FILE__, __LINE__)
