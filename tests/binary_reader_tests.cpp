#include "core/binary_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void check(bool condition, int line) {
    if (!condition) {
        std::cerr << "Check failed at line " << line << '\n';
        std::exit(1);
    }
}

template <typename Function>
void check_throws(Function&& function, int line) {
    try {
        function();
    } catch (const std::exception&) {
        return;
    }
    std::cerr << "Expected exception at line " << line << '\n';
    std::exit(1);
}

} // namespace

#define CHECK(expression) check((expression), __LINE__)
#define CHECK_THROWS(expression) check_throws([&] { static_cast<void>(expression); }, __LINE__)

int main() {
    constexpr std::array<std::byte, 15> bytes = {
        std::byte{0x01}, std::byte{0x02}, std::byte{0x03}, std::byte{0x04},
        std::byte{0x05}, std::byte{0x06}, std::byte{0x07}, std::byte{0x08},
        std::byte{0x09}, std::byte{0x0a}, std::byte{0x0b}, std::byte{0x0c},
        std::byte{0x0d}, std::byte{0x0e}, std::byte{0x0f},
    };
    jill::BinaryReader reader(bytes);
    CHECK(reader.position() == 0);
    CHECK(reader.remaining() == bytes.size());
    CHECK(reader.read_u8() == 0x01);
    CHECK(reader.read_u16_le() == 0x0302);
    CHECK(reader.read_u32_le() == 0x07060504);
    CHECK(reader.read_u64_le() == 0x0f0e0d0c0b0a0908ULL);
    CHECK(reader.empty());
    CHECK_THROWS(reader.read_u8());

    reader.seek(1);
    auto nested = reader.read_reader(4);
    CHECK(reader.position() == 5);
    CHECK(nested.read_u32_le() == 0x05040302);
    CHECK(nested.empty());
    CHECK_THROWS(nested.read_u8());
    CHECK(reader.read_u8() == 0x06);
    reader.skip(2);
    CHECK(reader.position() == 8);
    CHECK_THROWS(reader.skip(8));
    CHECK_THROWS(reader.seek(16));

    const auto path = std::filesystem::temp_directory_path() / "jill-recomp-reader-test.bin";
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const auto loaded = jill::read_file_bytes(path, bytes.size());
    CHECK(loaded.size() == bytes.size());
    CHECK(loaded[14] == std::byte{0x0f});
    CHECK_THROWS(jill::read_file_bytes(path, bytes.size() - 1));
    std::filesystem::remove(path);

    std::cout << "Binary reader tests passed\n";
    return 0;
}
