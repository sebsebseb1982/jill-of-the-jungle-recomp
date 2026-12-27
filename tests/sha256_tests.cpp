#include "core/sha256.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool condition, int line) {
    if (!condition) {
        std::cerr << "Check failed at line " << line << '\n';
        std::exit(1);
    }
}
}

#define CHECK(expression) check((expression), __LINE__)

int main() {
    using jill::Sha256;
    using jill::sha256;

    CHECK(sha256(std::string_view{}) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256(std::string_view("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256(std::string_view("The quick brown fox jumps over the lazy dog")) ==
           "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");

    const std::string input(100000, 'x');
    Sha256 whole;
    whole.update(std::as_bytes(std::span<const char>(input.data(), input.size())));
    const auto whole_digest = whole.finish();

    Sha256 split;
    for (std::size_t offset = 0; offset < input.size(); offset += 997) {
        const std::size_t count = std::min<std::size_t>(997, input.size() - offset);
        split.update(std::as_bytes(std::span<const char>(input.data() + offset, count)));
    }
    const auto split_digest = split.finish();
    CHECK(whole_digest == split_digest);

    const auto path = std::filesystem::temp_directory_path() / "jill-recomp-sha256-test.bin";
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output << "abc";
    }
    CHECK(jill::sha256_file(path) == sha256(std::string_view("abc")));
    std::filesystem::remove(path);

    std::cout << "SHA-256 tests passed\n";
    return 0;
}
